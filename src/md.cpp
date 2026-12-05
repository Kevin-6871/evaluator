#include "md.hpp"
#include <windows.h>
#include <psapi.h>
#include <immintrin.h>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <thread>

namespace myd
{

#if defined(_MSC_VER)
#define MYD_NOINLINE __declspec(noinline)
#else
#define MYD_NOINLINE __attribute__((noinline))
#endif

	// ==================== CPUTimer ====================
	void CPUTimer::calibrate()
	{
		LARGE_INTEGER qpc_freq, qpc_start, qpc_end;
		QueryPerformanceFrequency(&qpc_freq);
		uint64_t tsc_start = __rdtsc();
		QueryPerformanceCounter(&qpc_start);
		LARGE_INTEGER qpc_target;
		qpc_target.QuadPart = qpc_start.QuadPart + (qpc_freq.QuadPart / 20);
		do
		{
			QueryPerformanceCounter(&qpc_end);
		} while (qpc_end.QuadPart < qpc_target.QuadPart);
		uint64_t tsc_end = __rdtsc();
		double elapsed_ns = (double)(qpc_end.QuadPart - qpc_start.QuadPart) / qpc_freq.QuadPart * 1e9;
		freq_ns = elapsed_ns / (tsc_end - tsc_start);
	}

	void CPUTimer::mark()
	{
		if (start_tsc == 0)
		{
			calibrate();
			start_tsc = __rdtsc();
			elapsed_cpu_ms = 0.0;
		}
		else
		{
			uint64_t end_tsc = __rdtsc();
			elapsed_cpu_ms = (end_tsc - start_tsc) * freq_ns / 1e6;
			start_tsc = end_tsc;
		}
	}

	// ==================== MemTracker ====================
	size_t MemTracker::getCurrentPrivateBytes()
	{
		PROCESS_MEMORY_COUNTERS_EX pmc{};
		if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc)))
		{
			return pmc.PrivateUsage;
		}
		return 0;
	}

	void MemTracker::mark()
	{
		size_t current = getCurrentPrivateBytes();
		if (current > peak_private_bytes)
			peak_private_bytes = current;
	}

	// ==================== CoreBinder ====================
	CoreBinder::CoreBinder(int coreID) : oldMask(0), bound(false)
	{
		if (coreID < 0 || coreID > 63)
			return;
		DWORD_PTR newMask = 1ULL << coreID;
		oldMask = SetThreadAffinityMask(GetCurrentThread(), newMask);
		bound = (oldMask != 0);
	}
	CoreBinder::~CoreBinder()
	{
		if (bound && oldMask)
			SetThreadAffinityMask(GetCurrentThread(), oldMask);
	}

	// ==================== OJTimer: 4 域固定内核 ====================
	// 每个内核都是"固定源码、单线程、无异常、无内联汇编"的 tight loop，
	// 保证任何机器、任何次运行执行完全相同的机器指令序列。
	// 每轮指令数常量 kInstPerIter[] 由发布二进制的循环体反汇编静态推导。

	MYD_NOINLINE uint64_t OJTimer::runIntALU(uint64_t iters)
	{
		uint64_t v = 123456789ULL;
		volatile uint64_t sink = 0;
		for (uint64_t i = 0; i < iters; ++i)
		{
			v = v * 6364136223846793005ULL + 1442695040888963407ULL;
			v ^= (v >> 33);
			sink = v;
		}
		(void)sink;
		return iters;
	}

	MYD_NOINLINE uint64_t OJTimer::runFloatMath(uint64_t iters)
	{
		float x = 1.000001f, y = 0.999999f;
		volatile float sink = 0.0f;
		for (uint64_t i = 0; i < iters; ++i)
		{
			x = x * 1.000001f + y;
			y = y * 0.999999f;
			__m128 a = _mm_set_ss(x);
			a = _mm_sqrt_ss(a);
			x = _mm_cvtss_f32(a);
			sink = x;
		}
		(void)sink;
		return iters;
	}

	MYD_NOINLINE uint64_t OJTimer::runMemOps(uint64_t iters)
	{
		static volatile unsigned char s_buf[1u << 20]; // 1MB 缓存不友好
		const size_t mask = (1u << 20) - 1;
		size_t idx = 0;
		volatile unsigned char sink = 0;
		for (uint64_t i = 0; i < iters; ++i)
		{
			idx = (idx + 64) & mask;
			unsigned char v = (unsigned char)(s_buf[idx] + (idx >> 8));
			s_buf[idx] = v;
			sink = v;
		}
		(void)sink;
		return iters;
	}

	MYD_NOINLINE uint64_t OJTimer::runBranch(uint64_t iters)
	{
		static volatile unsigned char s_data[1u << 20]; // 预填伪随机使分支不可预测
		static volatile unsigned char s_taken = 0;
		static bool s_seeded = false;
		if (!s_seeded)
		{
			uint32_t s = 0x9E3779B9u;
			for (size_t i = 0; i < (1u << 20); ++i)
			{
				s = s * 1664525u + 1013904223u;
				s_data[i] = (unsigned char)(s >> 24);
			}
			s_seeded = true;
		}
		const size_t mask = (1u << 20) - 1;
		size_t idx = 0;
		uint64_t acc = 0;
		volatile uint64_t sink = 0;
		for (uint64_t i = 0; i < iters; ++i)
		{
			idx = (idx + 8) & mask;
			unsigned char c = s_data[idx];
			// 必须保留真实条件跳转: else 分支带有副作用(volatile 写), 编译器无法用 cmov 替代
			if (c < 128)
				acc += c;
			else
			{
				acc ^= c;
				s_taken ^= 1;
			}
			sink = acc;
		}
		(void)sink;
		(void)s_taken;
		return iters;
	}

	// ==================== OJTimer: 计时与校准 ====================
	OJTimer &OJTimer::getInstance()
	{
		static OJTimer instance;
		return instance;
	}

	// 单线程用户态 CPU 时间 (ms)。★ 节拍口径 (GetThreadTimes 按系统时钟 ~15.6ms 节拍更新):
	// 短区间差值会被量化到 15.625ms 整数倍, 区间短于节拍时差值为 0, 同一 (迭代数, 量化值)
	// 组合跨次校准反复出现 —— 即"参数为 0 / 参数重复"两大症状的根源。仅作为 QPC 不可用时的兜底。
	static double threadUserCPUMs()
	{
		FILETIME c, e, k, u;
		GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u);
		ULARGE_INTEGER ul;
		ul.LowPart = u.dwLowDateTime;
		ul.HighPart = u.dwHighDateTime;
		return ul.QuadPart / 10000.0;
	}

	// Windows 线程优先级 HIGH 规范值 = 2 (部分工具链头文件缺失该常量, 直接按规范值定义)
	static const DWORD kThreadPriorityHigh = 2;

	// 运行 4 域内核之一 (各测量口径共用, 保证任何口径下执行的机器指令序列完全一致)
	static void runKernel(int d, uint64_t iters)
	{
		switch (static_cast<OJDomain>(d))
		{
			case OJDomain::IntALU:
				OJTimer::runIntALU(iters);
				break;
			case OJDomain::FloatMath:
				OJTimer::runFloatMath(iters);
				break;
			case OJDomain::MemOps:
				OJTimer::runMemOps(iters);
				break;
			case OJDomain::Branch:
				OJTimer::runBranch(iters);
				break;
		}
	}

	double OJTimer::runDomainCPUMs(int d, uint64_t iters)
	{
		const double t0 = threadUserCPUMs();
		runKernel(d, iters);
		const double t1 = threadUserCPUMs();
		return t1 - t0;
	}

	// 高分辨率域测量 (QPC 口径, ms)。校准核为单线程、绑核、无阻塞的紧循环,
	// 其间 "墙钟差 == 用户态 CPU 时间", 与判题的用户态口径一致; QPC 分辨率典型 ~ns,
	// 不受时钟节拍量化, 从根上消除 0 值与重复值。失败 (QPC 不可用) 返回 -1。
	static double runDomainQPCMs(int d, uint64_t iters)
	{
		LARGE_INTEGER f, t0, t1;
		if (!QueryPerformanceFrequency(&f) || f.QuadPart <= 0)
			return -1.0;
		QueryPerformanceCounter(&t0);
		runKernel(d, iters);
		QueryPerformanceCounter(&t1);
		return (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart;
	}

	OJTimerResult OJTimer::doCalibrate(int bindCore, double refFactor)
	{
		OJTimerResult res;
		// 先给 res.stable 赋值并由后续失败分支清零
		res.stable = true;

		if (refFactor <= 0.0)
			refFactor = kDefaultRefFactor;
		res.refIPS = refFactor * 1e8; // 参考指令数 = 输入值(IPC×GHz) × 1e8 (必须先于域循环, 因子计算依赖它)
		refIPS = res.refIPS;

		const double instPerIter[4] = {(double)kInstPerIter[static_cast<int>(OJDomain::IntALU)], (double)kInstPerIter[static_cast<int>(OJDomain::FloatMath)],
									   (double)kInstPerIter[static_cast<int>(OJDomain::MemOps)], (double)kInstPerIter[static_cast<int>(OJDomain::Branch)]};

		const double *const ipi = instPerIter;

		LARGE_INTEGER wf, wt1, wt2;
		QueryPerformanceFrequency(&wf);
		QueryPerformanceCounter(&wt1);
		res.highResTiming = (wf.QuadPart > 0); // 能否使用 QPC 高分辨率口径; 否则回落系统时钟节拍

		// ★ 实测放到专用工作线程:
		//   1) 绑核: 指定核优先, 未指定则绑核 0 (混合架构 CPU 的首个 P 核),
		//      避免测量线程在 P/E 核间跳动使数值不可重复 (基线实测综合因子 ±45% 漂移的主因);
		//   2) HIGH 优先级: QPC 口径统计的是墙钟周期, 被抢占的时间会计入, 高优先级下
		//      实测循环基本不被抢占, "墙钟差 == 用户态 CPU 时间" 的等价性才成立;
		//   3) 调用线程 (GUI) 不再被阻塞数秒。
		const int measCore = (bindCore >= 0 && bindCore <= 63) ? bindCore : 0;
		{
			std::thread meas([&res, measCore, ipi]() {
				CoreBinder binder(measCore);
				const DWORD oldPri = SetThreadPriority(GetCurrentThread(), kThreadPriorityHigh);

				// 探测一次高分辨率口径 (病态系统 QPC 可能不可用, 则全程回落节拍口径)
				const bool hr = (res.highResTiming && runDomainQPCMs(0, 1024) >= 0.0);
				res.highResTiming = hr;
				auto timeMs = [&](int d, uint64_t iters) -> double {
					return hr ? runDomainQPCMs(d, iters) : runDomainCPUMs(d, iters);
				};

				// 机器级预热 (~2s): 4 内核各按 ~500ms 墙钟预算跑一段, 让冷启动/待机
				// 后的 CPU 尽快进入持续负载的 turbo 稳态, 压低首轮校准与后续校准间的偏差
				{
					LARGE_INTEGER f0, p0, p1;
					if (QueryPerformanceFrequency(&f0) && f0.QuadPart > 0)
						for (int d = 0; d < 4; ++d)
						{
							QueryPerformanceCounter(&p0);
							for (;;)
							{
								runKernel(d, 1u << 20);
								QueryPerformanceCounter(&p1);
								if ((double)(p1.QuadPart - p0.QuadPart) * 1000.0 / (double)f0.QuadPart >= 500.0)
									break;
							}
						}
				}

				for (int d = 0; d < 4; ++d)
				{
					// 预热 (冷缓存/分支预测器/首次页缺失不纳入统计)
					runKernel(d, 8192);

					// 逐步放大轮数, 压低相对误差 (节拍口径下同时保证超过系统时钟节拍)
					uint64_t iters = 1u << 20;
					double ms = timeMs(d, iters);
					int guard = 0;
					while (ms < 30.0 && guard++ < 12 && iters < (1ull << 40))
					{
						iters *= 4;
						ms = timeMs(d, iters);
					}
					if (!(ms > 0.0))
					{
						// 该域完全测不出: 显式清零 (0 = 无效), 不再沿用默认 1.0 冒充健康
						res.domainIPS[d] = 0.0;
						res.domainCPUMs[d] = 0.0;
						res.domainFactor[d] = 0.0;
						res.stable = false;
						continue;
					}
					double itersPerMs = (double)iters / ms;

					// 持续预热 (~512ms): 让核心 turbo 沉降到持续负载频率,
					// 压制"突发峰值 vs 持续频率"造成的跨轮偏差
					const uint64_t warmIt = (uint64_t)(itersPerMs * 512.0);
					if (warmIt > 0)
						timeMs(d, warmIt);

					// 多时长交叉取中位数: 中位数对 turbo 瞬态不敏感;
					// (旧"取每指令耗时最小"实为选最大 IPS, 恰好选中突发样本, 偏差被放大)
					struct Pick
					{
						double ips;
						double ms;
					};
					Pick picks[3];
					int np = 0;
					for (double target : kCalibTargetMs)
					{
						uint64_t it = (uint64_t)(itersPerMs * target) + 8;
						if (it < 64)
							it = 64;
						double m = timeMs(d, it);
						if (m < 20.0)
						{ // 单次测量时长下限兜底 (高分辨率口径下为相对误差下限)
							it *= 8;
							m = timeMs(d, it);
						}
						if (!(m > 0.0) || ipi[d] <= 0.0)
							continue;
						picks[np++] = {((double)it * ipi[d]) * 1000.0 / m, m};
					}
					double bestIPS = 0.0;
					double bestMs = 0.0;
					if (np > 0)
					{
						std::sort(picks, picks + np, [](const Pick &a, const Pick &b) { return a.ips < b.ips; });
						const int mid = np / 2;
						// 偶数样本取中间两值平均, 奇数取中位
						bestIPS = (np % 2 == 0) ? (picks[mid - 1].ips + picks[mid].ips) * 0.5 : picks[mid].ips;
						bestMs = (np % 2 == 0) ? (picks[mid - 1].ms + picks[mid].ms) * 0.5 : picks[mid].ms;
					}

					// 零值兜底: 若该域所有目标档都未测出 (全部 0), 加长区间再试一次;
					// 仍为 0 则因子记 0 并标记该域无效 (几何平均自动跳过)
					if (bestIPS <= 0.0 && ipi[d] > 0.0)
					{
						uint64_t big = 1ull << 26;
						double m = 0.0;
						int guard2 = 0;
						while (m < 200.0 && guard2++ < 14 && big < (1ull << 44))
						{
							big *= 4;
							m = timeMs(d, big);
						}
						if (m > 0.0)
						{
							bestIPS = ((double)big * ipi[d]) * 1000.0 / m;
							bestMs = m;
						}
					}

					res.domainIPS[d] = bestIPS;
					res.domainCPUMs[d] = bestMs;
					res.domainFactor[d] = (bestIPS > 0.0 && res.refIPS > 0.0) ? bestIPS / res.refIPS : 0.0;
					if (!(res.domainFactor[d] > 0.0))
						res.stable = false;
				}

				SetThreadPriority(GetCurrentThread(), oldPri);
			});
			meas.join();
		}

		double g = 1.0;
		int valid = 0;
		for (int d = 0; d < 4; ++d)
		{
			if (res.domainFactor[d] > 0.0 && std::isfinite(res.domainFactor[d]))
			{
				g *= res.domainFactor[d];
				++valid;
			}
		}
		double gmean = (valid > 0) ? pow(g, 1.0 / (double)valid) : 1.0;
		if (!(gmean > 0.0) || !std::isfinite(gmean))
			gmean = 1.0;
		res.speedFactor = gmean;
		speedFactor = gmean;
		if (valid < 4)
			res.stable = false; // 任一域失败即视为校准不稳定

		QueryPerformanceCounter(&wt2);
		res.calibWallMs = (wf.QuadPart > 0) ? (wt2.QuadPart - wt1.QuadPart) * 1000.0 / (double)wf.QuadPart : 0.0;

		return res;
	}

	double OJTimer::toOJTime(double localTimeMs) const
	{
		return (localTimeMs < 0.0 || speedFactor <= 0.0) ? localTimeMs : localTimeMs * speedFactor;
	}

} // namespace myd