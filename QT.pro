QT += widgets core
CONFIG += c++17
SOURCES += src/main.cpp src/md.cpp src/evaluator.cpp src/difftool.cpp src/record.cpp src/jsonc.cpp src/config.cpp src/selftest.cpp
SOURCES += src/plugin.cpp
HEADERS += src/md.hpp src/evaluator.hpp src/difftool.hpp src/paths.hpp src/record.hpp src/jsonc.hpp src/config.hpp src/selftest.hpp
HEADERS += src/plugin.hpp
LIBS += -ldwmapi -lpsapi
LIBS += -luser32 -ladvapi32
win32: {
    LIBS += -lole32 -lshell32
    # MSIX 打包时嵌入应用图标 (独立 exe 也受益)
    ICON = msix/Assets/app.ico
}
# 数据根目录编译期开关: qmake ... DATA_ROOT=appdata 时把可写数据根固定到 %LOCALAPPDATA%\<appId>\
# (MSIX 容器内安装目录只读, 全部可写数据须落此处); 默认 (DATA_ROOT=local/不传) 保持本地开发行为, 容器探测兜底。
equals(DATA_ROOT, appdata): DEFINES += KJUDGER_DATA_ROOT_APPDATA
DEFINES += QT_WIDGETS_HIGHDPI
TRANSLATIONS += QT_zh_CN.ts
