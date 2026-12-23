#ifndef PLUGIN_HPP
#define PLUGIN_HPP

#include <QString>
#include <QLibrary>

// ==================== 格式插件扩展契约 (P0 最小 ABI v1) ====================
// 主机侧 loader: 仅加载已知插件 <dataRoot>format_plugins\mb_format_migrate.dll。
// C 导出 + UTF-8 JSON 跨界; 字符串缓冲区由主机提供 (避免跨 DLL 内存所有权)。
// 完整插件管理/任意 DLL 加载/版本协商属后续阶段。
namespace myd
{
namespace plugin
{
	// 主机提供给插件的调用上下文 (P0: 仅父窗口; 版本字段向后兼容)
	struct HostContextV1
	{
		int abiVersion = 1;
		void *parentWindow = nullptr; // QWidget* (插件自弹迁移预览对话框)
	};

	// 插件导出函数指针 (mb_plugin_*)
	typedef int (*FnAbiversion)();
	typedef const char *(*FnPluginName)();
	typedef int (*FnCanMigrate)(HostContextV1 *, const char *projectDirUtf8, char *errOut, int errCap);
	typedef int (*FnInteractiveMigrate)(HostContextV1 *, const char *projectDirUtf8, const char *sourceFileUtf8,
									   char *resultJson, int jsonCap, char *errOut, int errCap);
	typedef int (*FnAutoMigrate)(HostContextV1 *, const char *projectDirUtf8, const char *sourceFileUtf8,
								char *resultJson, int jsonCap, char *errOut, int errCap);

	struct MigratePlugin
	{
		bool loaded = false;
		QString error;			 // 加载失败原因 (用户可见)
		QString dllPath;
		QLibrary library;
		FnAbiversion abiversion = nullptr;
		FnPluginName pluginName = nullptr;
		FnCanMigrate canMigrate = nullptr;
		FnInteractiveMigrate interactiveMigrate = nullptr;
	};

	// 插件目录: <可写数据根>format_plugins\ (空则应用目录), 与 paths.hpp 语义一致
	QString pluginDir();
	// 加载已知迁移插件 (缺文件/ABI 不符/导出缺失 → loaded=false + error)
	bool loadMigratePlugin(MigratePlugin &out);
} // namespace plugin
} // namespace myd

#endif // PLUGIN_HPP
