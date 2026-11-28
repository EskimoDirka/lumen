QT += core testlib
CONFIG += c++17 testcase
TARGET = lumen_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/monitor.h ../src/runner.h ../src/theme.h ../src/translator.h
SOURCES += lumen_tests.cpp ../src/monitor.cpp ../src/runner.cpp ../src/theme.cpp ../src/translator.cpp
