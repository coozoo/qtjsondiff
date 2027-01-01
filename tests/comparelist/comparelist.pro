# QJsonCompareList: rows, rules, rule sets, log, folder pairs.
# Built standalone: `cd tests/comparelist && qmake6 && make`
# Run with:        `QT_QPA_PLATFORM=offscreen ./tst_comparelist`

QT += testlib widgets network

CONFIG += console testcase
CONFIG -= app_bundle

TARGET = tst_comparelist

INCLUDEPATH += ../..

SOURCES += \
    test_comparelist.cpp \
    ../../qjsoncomparelist.cpp \
    ../../jsonrulecompare.cpp \
    ../../jsonrulecompare_v2.cpp \
    ../../rulecomparecli.cpp \
    ../../qjsondiff.cpp \
    ../../qjsoncontainer.cpp \
    ../../qjsonmodel.cpp \
    ../../qjsonitem.cpp \
    ../../jsondiffengine.cpp \
    ../../jsonitemdelegate.cpp \
    ../../jsonsyntaxhighlighter.cpp \
    ../../httprequestconfig.cpp \
    ../../httprequestconfigwidget.cpp \
    ../../httprequestconfigdialog.cpp \
    ../../preferences/preferences.cpp

HEADERS += \
    ../../qjsoncomparelist.h \
    ../../jsonrulecompare.h \
    ../../rulecomparecli.h \
    ../../qjsondiff.h \
    ../../qjsoncontainer.h \
    ../../qjsonmodel.h \
    ../../qjsonitem.h \
    ../../jsondiffengine.h \
    ../../jsonitemdelegate.h \
    ../../jsonsyntaxhighlighter.h \
    ../../httprequestconfig.h \
    ../../httprequestconfigwidget.h \
    ../../httprequestconfigdialog.h \
    ../../preferences/preferences.h

RESOURCES += ../../qjsontreeview.qrc

LIBS += -lz
