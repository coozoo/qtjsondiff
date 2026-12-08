# Command line modes and --config* resolution of the demo app.
# Built standalone: `cd tests/cli && qmake6 && make`
# Run with:        `QT_QPA_PLATFORM=offscreen ./tst_cli`

QT += testlib widgets

CONFIG += console testcase c++17
CONFIG -= app_bundle

TARGET = tst_cli

INCLUDEPATH += ../..

SOURCES += \
    test_cli.cpp \
    ../../commandlineparser.cpp

HEADERS += \
    ../../commandlineparser.h
