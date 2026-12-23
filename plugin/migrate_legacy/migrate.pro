QT += widgets core
CONFIG += c++17 plugin dll
TEMPLATE = lib
TARGET = mb_format_migrate
DEFINES += MB_FORMAT_MIGRATE_LIBRARY
INCLUDEPATH += ../../src
SOURCES += migrate_main.cpp ../../src/jsonc.cpp ../../src/config.cpp
HEADERS += abi.h ../../src/jsonc.hpp ../../src/config.hpp
