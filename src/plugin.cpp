#include "plugin.hpp"
#include "paths.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace myd
{
namespace plugin
{
	QString pluginDir()
	{
		const QString root = myd::writableDataRoot();
		if (!root.isEmpty())
			return root + QStringLiteral("format_plugins/");
		return QCoreApplication::applicationDirPath() + QStringLiteral("/format_plugins/");
	}

	bool loadMigratePlugin(MigratePlugin &p)
	{
		const QString dir = pluginDir();
		p.dllPath = dir + QStringLiteral("mb_format_migrate.dll");
		if (!QFileInfo::exists(p.dllPath))
		{
			p.error = QStringLiteral("迁移插件未安装 (%1 不存在)").arg(p.dllPath);
			return false;
		}
		p.library.setFileName(p.dllPath);
		if (!p.library.load())
		{
			p.error = QStringLiteral("迁移插件加载失败: %1").arg(p.library.errorString());
			return false;
		}
		p.abiversion = (FnAbiversion)p.library.resolve("mb_format_plugin_abiversion");
		p.pluginName = (FnPluginName)p.library.resolve("mb_format_plugin_name");
		p.canMigrate = (FnCanMigrate)p.library.resolve("mb_plugin_can_migrate");
		p.interactiveMigrate = (FnInteractiveMigrate)p.library.resolve("mb_plugin_interactive_migrate");
		if (!p.abiversion || !p.pluginName || !p.canMigrate || !p.interactiveMigrate)
		{
			p.error = QStringLiteral("迁移插件导出不完整 (缺 mb_plugin_* 导出)");
			p.library.unload();
			return false;
		}
		if (p.abiversion() != 1)
		{
			p.error = QStringLiteral("迁移插件 ABI 版本不符 (期望 1, 实际 %1)").arg(p.abiversion());
			p.library.unload();
			return false;
		}
		p.loaded = true;
		return true;
	}
} // namespace plugin
} // namespace myd
