// ==================== 格式插件 ABI (P0 v1) ====================
// C 导出 + UTF-8 JSON 跨界; 字符串缓冲区由主机提供。
// 主机侧镜像定义见 src/plugin.hpp (HostContextV1)。
#ifndef MB_FORMAT_ABI_H
#define MB_FORMAT_ABI_H

#include <QtGlobal>

typedef struct MbHostContextV1
{
	int abiVersion = 1;
	void *parentWindow = nullptr; // QWidget*
} MbHostContextV1;

typedef int (*MbFnCanMigrate)(MbHostContextV1 *, const char *projectDirUtf8, char *errOut, int errCap);
typedef int (*MbFnInteractiveMigrate)(MbHostContextV1 *, const char *projectDirUtf8, const char *sourceFileUtf8,
									  char *resultJson, int jsonCap, char *errOut, int errCap);
typedef int (*MbFnAutoMigrate)(MbHostContextV1 *, const char *projectDirUtf8, const char *sourceFileUtf8,
							   char *resultJson, int jsonCap, char *errOut, int errCap);

// 返回值约定:
//   can_migrate: 1 = 可迁移, 0 = 不可 (原因写 errOut)
//   interactive_migrate: 1 = 完成 (resultJson 有效), 0 = 未迁移/取消/失败 (原因写 errOut)
// resultJson: {"migrated":true,"configPath":"...","mode":"single|batch","reason":"..."}

#endif // MB_FORMAT_ABI_H
