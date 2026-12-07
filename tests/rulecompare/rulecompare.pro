# Rule-based JSON compare (JsonRuleCompare). The first tests are the ones
# qtgwclient's compare had, kept word for word: the output must not change.
# Built standalone: `cd tests/rulecompare && qmake6 && make`
# Run with:        `./tst_rulecompare`

QT += core testlib
QT -= gui

CONFIG += console testcase c++17
CONFIG -= app_bundle

TARGET = tst_rulecompare

INCLUDEPATH += ../..
DEFINES += SRCDIR=\\\"$$PWD/\\\"

SOURCES += \
    test_rulecompare.cpp \
    ../../jsonrulecompare.cpp \
    ../../jsonrulecompare_v2.cpp

HEADERS += \
    ../../jsonrulecompare.h
