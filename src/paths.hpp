#pragma once
#include <QDir>
#include <QString>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace myd
{
	// 可写数据根目录 (统一入口):
	//   编译期开关 KJUDGER_DATA_ROOT_APPDATA (由 qmake DATA_ROOT=appdata 注入):
	//     直接返回 %LOCALAPPDATA%\<appId>\ (QStandardPaths::AppLocalDataLocation, 包内 Qt 自动补包隔离前缀)。
	//     MSIX 打包运行与"想落 LOCALAPPDATA"的发布构建均走此分支。
	//   宏外 (默认本地开发): 仅当检测到 MSIX 容器 (EXTENDED_PLUGIN_DLLS 存在) 时返回 %LOCALAPPDATA%\<appId>\,
	//     否则返回空串, 调用方继续使用原来的应用目录 / 当前目录等可写路径 (本地开发零回归)。
	inline QString writableDataRoot()
	{
#ifdef KJUDGER_DATA_ROOT_APPDATA
		const QString local = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
		if (local.isEmpty())
			return QString();
		const QString probe = local + "/.w";
		if (QDir().mkpath(local))
		{
			QFile f(probe);
			if (f.open(QIODevice::WriteOnly))
			{
				f.close();
				QFile::remove(probe);
				return local + "/";
			}
		}
		return QString();
#else
#ifdef Q_OS_WIN
		// 检测是否为 MSIX 容器内进程: 容器内存在扩展插件目录变量;
		// 且 AppDataLocal 在容器内是可写的 (安装目录则只读)
		if (GetEnvironmentVariableW(L"EXTENDED_PLUGIN_DLLS", nullptr, 0) > 0)
		{
			const QString local = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
			if (!local.isEmpty())
			{
				const QString probe = local + "/.w";
				if (QDir().mkpath(local))
				{
					QFile f(probe);
					if (f.open(QIODevice::WriteOnly))
					{
						f.close();
						QFile::remove(probe);
						return local + "/";
					}
				}
			}
		}
#endif
		return QString();
#endif
	}
} // namespace myd
