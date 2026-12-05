QT += widgets core
CONFIG += c++17
SOURCES += src/main.cpp src/md.cpp src/evaluator.cpp src/difftool.cpp
HEADERS += src/md.hpp src/evaluator.hpp src/difftool.hpp
LIBS += -ldwmapi -lpsapi
LIBS += -luser32 -ladvapi32
win32: {
    LIBS += -lole32 -lshell32
}
DEFINES += QT_WIDGETS_HIGHDPI
TRANSLATIONS += QT_zh_CN.ts
