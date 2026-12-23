// ============================================================
// 最小 testlib 兼容头 (KJudger P0 内置版, 仅 checker 侧)
// 支持约定: registerTestlibCmd + 退出码协议 + "#" 部分分输出。
// 与官方 testing-library/testlib 的差异 (完整实现可通过全局设置
// "testlib 头目录" 指定替换):
//   - 仅提供 checker 常用 API (无 validator/interactor/生成器)
//   - argv: [exe, input, output, ans]
//   - 退出码: 0=OK(或部分分), 3=PE, 4=WA
//   - 部分分: quitp 输出 "# <fraction> <reason>" (fraction ∈ [0,1])
// ============================================================
#ifndef KJUDGER_MIN_TESTLIB_H
#define KJUDGER_MIN_TESTLIB_H

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <string>
#include <fstream>
#include <sstream>
#include <iostream>

namespace min_testlib
{
	static std::ifstream g_in, g_out, g_ans;

	inline std::istream &infStream() { return g_in; }   // 输入
	inline std::istream &oufStream() { return g_out; }  // 选手输出
	inline std::istream &ansStream() { return g_ans; }  // 答案

	inline void minInit(int argc, char **argv)
	{
		if (argc < 4)
		{
			fprintf(stderr, "checker args: <input> <output> <answer>\n");
			exit(4);
		}
		g_in.open(argv[1]);
		g_out.open(argv[2]);
		g_ans.open(argv[3]);
		if (!g_in.is_open() || !g_out.is_open() || !g_ans.is_open())
		{
			fprintf(stderr, "checker cannot open streams\n");
			exit(4);
		}
	}

	[[noreturn]] inline void quit(int code, const char *msg)
	{
		if (msg && msg[0]) fprintf(stderr, "%s\n", msg);
		std::cout.flush();
		exit(code);
	}

	// WA 判定 (退出码 4)
	[[noreturn]] inline void quitf(const char *fmt, ...)
	{
		char buf[512];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(buf, sizeof(buf), fmt, ap);
		va_end(ap);
		quit(4, buf);
	}

	// 满分判定 (退出码 0, 无 "#" 行 → 评测端计满分)
	[[noreturn]] inline void quitok(const char *msg)
	{
		quit(0, msg ? msg : "ok");
	}

	// PE 判定 (退出码 3)
	[[noreturn]] inline void quitpe(const char *msg)
	{
		quit(3, msg ? msg : "presentation error");
	}

	// 部分分: 输出 "# <fraction> <reason>" 并以 0 退出; fraction ∈ [0,1]
	// 越界视为 checker 自身错误 (退出码 4, 评测端按异常处理)
	inline void quitp(double part, const char *msg)
	{
		if (!(part >= 0.0 && part <= 1.0))
		{
			fprintf(stderr, "invalid partial score: %f\n", part);
			exit(4);
		}
		char buf[64];
		snprintf(buf, sizeof(buf), "%.10f", part);
		// 去尾零 (保持十进制精确可解析)
		std::string f(buf);
		size_t dot = f.find('.');
		if (dot != std::string::npos)
		{
			size_t last = f.find_last_not_of('0');
			if (last != std::string::npos && last >= dot)
				f = f.substr(0, last + 1);
			if (!f.empty() && f.back() == '.') f.pop_back();
			if (f.empty()) f = "0";
		}
		printf("# %s %s\n", f.c_str(), msg ? msg : "");
		std::cout.flush();
		exit(0);
	}

	// 常用读取助手 (出错 → WA)
	inline std::string readToken(std::istream &s, const char *who)
	{
		std::string t;
		if (!(s >> t))
			quitf("%s: unexpected EOF", who);
		return t;
	}
	inline std::string readLine(std::istream &s, const char *who)
	{
		std::string l;
		if (!std::getline(s, l))
			quitf("%s: unexpected EOF", who);
		return l;
	}
} // namespace min_testlib

// 标准入口: 在 main 中调用 registerTestlibCmd(argc, argv) 完成流初始化
#define registerTestlibCmd(argc, argv) min_testlib::minInit((argc), (argv))

// 常用简写 (贴近官方 testlib 命名)
using min_testlib::infStream;
using min_testlib::oufStream;
using min_testlib::ansStream;
using min_testlib::quit;
using min_testlib::quitf;
using min_testlib::quitok;
using min_testlib::quitpe;
using min_testlib::quitp;
using min_testlib::readToken;
using min_testlib::readLine;

#endif // KJUDGER_MIN_TESTLIB_H
