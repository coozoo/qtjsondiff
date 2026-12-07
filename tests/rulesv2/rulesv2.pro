# Rules version 2 of JsonRuleCompare.
# Built standalone: `cd tests/rulesv2 && qmake6 && make`
# Run with:        `./tst_rulesv2`

QT += core testlib
QT -= gui

CONFIG += console testcase c++17
CONFIG -= app_bundle

TARGET = tst_rulesv2

INCLUDEPATH += ../..
DEFINES += SRCDIR=\\\"$$PWD/\\\"

SOURCES += \
    test_rulesv2.cpp \
    ../../jsonrulecompare.cpp \
    ../../jsonrulecompare_v2.cpp

HEADERS += \
    ../../jsonrulecompare.h
