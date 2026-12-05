#ifndef MD_HPP
#define MD_HPP

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <cstdint>
#include <cstdio>

#if defined(_MSC_VER) // for _mm_mfence / sqrtf
#include <intrin.h>	  // MSVC
#else
#include <x86intrin.h> // GCC/MinGW
#endif

static_assert(sizeof(void *) == 8 && sizeof(DWORD_PTR) == 8, "This library requires 64-bit Windows");

namespace myd
{

	// 用户态 CPU 计时器
	class CPUTimer
	{
	  public:
		CPUTimer() : start_tsc(0), elapsed_cpu_ms(0.0), freq_ns(0.0)
		{
		}
		void mark();
		double getCPUTimeMs() const
		{
			return elapsed_cpu_ms;
		}
	  private:
		uint64_t start_tsc;
		double elapsed_cpu_ms;
		double freq_ns;
		void calibrate();
	};

	// 内存峰值统计器 (Private Bytes)
	class MemTracker
	{
	  public:
		MemTracker() : peak_private_bytes(0)
		{
		}
		void mark();
		size_t getPeakPrivateBytes() const
		{
			return peak_private_bytes;
		}
	  private:
		size_t peak_private_bytes;
		static size_t getCurrentPrivateBytes();
	};

	// CPU 亲和性管理
	class CoreBinder
	{
	  public:
		explicit CoreBinder(int coreID = -1);
		~CoreBinder();
		CoreBinder(const CoreBinder &) = delete;
		CoreBinder &operator=(const CoreBinder &) = delete;
	  private:
		DWORD_PTR oldMask;
		bool bound;
	};

	// ==================== OJ 归一化计时器 (E1: 离线指令锚定 + 多域几何平均) ====================
	// 方案说明:
	//   1. 内核基准固定, 每域的"每轮动态指令数"在开发期用 llvm-objdump 静态推导后硬编码为
	//      常量 kInstPerIter[4]。同一发布版二进制 ≡ 同一指令数, 与运行所在 CPU 完全无关,
	//      这正是"指令数 × 固定参考 IPC"的落地形态。
	//   2. 本地测量: 专用高优先级线程 + 绑核 + QueryPerformanceCounter 高分辨率口径。
	//      校准核为"单线程、绑核、无阻塞"紧循环, 其间墙钟差即用户态 CPU 时间, 与判题
	//      的用户态口径一致且不受 GetThreadTimes 系统时钟节拍(~15.6ms)量化影响
	//      (量化会同时造成"区间差 0 → 参数为 0"与"(迭代数, 测量值)组合重复 → 参数重复")。
	//      节拍口径仅作为 QPC 不可用时的兜底 (runDomainCPUMs)。
	//   3. 参考刻度: refIPS = refFactor × 1e8, GUI 可配置 (refFactor = IPC × GHz)。
	//   4. 因子: factor_d = ips_d / refIPS; 综合 = 4 域几何平均。toOJTime(t) = t × 综合因子。

	enum class OJDomain : int
	{
		IntALU = 0,
		FloatMath = 1,
		MemOps = 2,
		Branch = 3
	};

	// 校准结果
	struct OJTimerResult
	{
		double speedFactor = 1.0;					   // 综合因子 (4 域几何平均)
		double refIPS = 0.0;						   // 参考机每秒指令数
		double domainFactor[4] = {1.0, 1.0, 1.0, 1.0}; // 各域因子 (0 = 该域无效)
		double domainIPS[4] = {0.0, 0.0, 0.0, 0.0};	   // 各域实测每秒指令
		double domainCPUMs[4] = {0.0, 0.0, 0.0, 0.0};  // 各域采用的(最优)本地用户态CPU时间
		double calibWallMs = 0.0;					   // 校准总耗时(墙钟)
		bool stable = false;						   // 是否得到有效因子
		bool highResTiming = true;					   // 是否使用 QPC 高分辨率口径 (false = 系统时钟节拍兜底)
	};

	// 默认参考机因子: IPC × GHz = 3.0 (等价 IPC=1 × GHz=3), 参考指令数 = factor × 1e8
	inline constexpr double kDefaultRefFactor = 3.0;

	// 离线锚定: 每循环轮数的动态机器指令数
	// (发布版二进制经 llvm-objdump 静态反汇编测得, 与 CPU 无关, 勿随意修改)
	//   IntALU   6.5   (O2 展开 ×4,   26 条指令/4轮)
	//   FloatMath 5.5  (O2 展开 ×4,   22 条指令/4轮)
	//   MemOps   8.0   (O2 展开 ×2,   16 条指令/2轮)
	//   Branch   10.0  (含真实不可预测条件跳转, 未展开)
	inline constexpr double kInstPerIter[4] = {
		6.5,  // IntALU
		5.5,  // FloatMath
		8.0,  // MemOps
		10.0, // Branch
	};

	// 绑核校准的目标时长档位 (ms): 多时长交叉后取中位数 (对 turbo 瞬态不敏感;
	// 取"最大 IPS"会选中突发样本, 跨轮偏差反而被放大), 每域测量前另有 ~512ms 持续预热
	inline constexpr double kCalibTargetMs[3] = {80.0, 160.0, 320.0};

	class OJTimer
	{
	  public:
		static OJTimer &getInstance();

		// 校准: 返回完整结果并缓存综合因子
		// bindCore 在 [0,63] 时绑该核实测; bindCore<0 表示未指定, 实测线程默认绑核 0
		// (混合架构 CPU 的首个 P 核), 避免 P/E 核跳动导致数值不可重复
		// refFactor = IPC × GHz 定义参考机 (参考指令数 = refFactor × 1e8)
		// 实际测量在专用高优先级线程中执行, 调用线程 (GUI) 不会阻塞数秒
		OJTimerResult doCalibrate(int bindCore, double refFactor);

		double getSpeedFactor() const
		{
			return speedFactor;
		}
		double getRefIPS() const
		{
			return refIPS;
		}
		double toOJTime(double localTimeMs) const;

		// 4 域内核 (对 selftest 开放, 固定负载、无异常、无 asm)
		static uint64_t runIntALU(uint64_t iters);
		static uint64_t runFloatMath(uint64_t iters);
		static uint64_t runMemOps(uint64_t iters);
		static uint64_t runBranch(uint64_t iters);

	  private:
		OJTimer() : speedFactor(1.0), refIPS(kDefaultRefFactor * 1e8)
		{
		}
		double speedFactor;
		double refIPS;

		// 运行域 d 的 iters 轮, 返回单线程用户态 CPU 时间(ms)
		static double runDomainCPUMs(int d, uint64_t iters);
	};

} // namespace myd

#endif