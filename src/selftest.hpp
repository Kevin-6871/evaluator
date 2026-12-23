#ifndef SELFTEST_HPP
#define SELFTEST_HPP

#include <QString>

// ==================== 纯函数自检 (--selftest <suite>) ====================
// 内嵌在应用内运行: 本机 shim/ETW 故障使新建 exe 无法启动 (挂 LdrInitShimEngineDynamic),
// 而应用 exe 路径受信任, 故纯函数测试随应用构建, 用 --selftest 触发, 结果打印 + 退出码。
namespace myd
{
	// 运行指定套件的纯函数断言; 返回失败数 (0 = 全过)。details 追加人类可读输出。
	// 套件: "config" (jsonc/Exact/比较模式/限制继承/slug/配置校验)
	int runSelfTest(const QString &suite, QString &details);
} // namespace myd

#endif // SELFTEST_HPP
