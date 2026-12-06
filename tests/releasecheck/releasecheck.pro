# Unit tests for ReleaseCheck (release tags, GitHub's answer; no network).
# Built standalone: `cd tests/releasecheck && qmake6 && make`
# Run with:        `./tst_releasecheck`

QT += testlib network
QT -= gui

CONFIG += console testcase
CONFIG -= app_bundle

TARGET = tst_releasecheck

INCLUDEPATH += ../../update

SOURCES += \
    tst_releasecheck.cpp \
    ../../update/releasecheck.cpp

HEADERS += \
    ../../update/releasecheck.h
