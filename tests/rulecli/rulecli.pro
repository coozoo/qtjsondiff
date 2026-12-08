# Console compare (qtjsondiff --compare): exit codes, folder pairing,
# pair lists, output formats.
# Built standalone: `cd tests/rulecli && qmake6 && make`
# Run with:        `./tst_rulecli`

QT += core testlib
QT -= gui

CONFIG += console testcase c++17
CONFIG -= app_bundle

TARGET = tst_rulecli

INCLUDEPATH += ../..

SOURCES += \
    test_rulecli.cpp \
    ../../rulecomparecli.cpp \
    ../../jsonrulecompare.cpp \
    ../../jsonrulecompare_v2.cpp

HEADERS += \
    ../../rulecomparecli.h \
    ../../jsonrulecompare.h
