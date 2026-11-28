QT += core gui qml quick quickcontrols2

CONFIG += c++17 release
TARGET = lumen
TEMPLATE = app

HEADERS += \
    src/cli.h \
    src/monitor.h \
    src/runner.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/cli.cpp \
    src/monitor.cpp \
    src/runner.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
