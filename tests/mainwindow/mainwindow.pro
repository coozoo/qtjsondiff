# Keeps the demo app's settings and its two tabs as they are: settings
# written by older versions must still restore the same tabs and paths.
# Built standalone: `cd tests/mainwindow && qmake6 && make`
# Run with:        `QT_QPA_PLATFORM=offscreen ./tst_mainwindow`

QT += testlib widgets network

CONFIG += console testcase c++17
CONFIG -= app_bundle

TARGET = tst_mainwindow

INCLUDEPATH += ../..

SOURCES += \
    test_mainwindow.cpp \
    ../../apptabs.cpp \
    ../../commandlineparser.cpp \
    ../../httprequestconfig.cpp \
    ../../httprequestconfigwidget.cpp \
    ../../httprequestconfigdialog.cpp \
    ../../icons.cpp \
    ../../jsondiffengine.cpp \
    ../../jsonitemdelegate.cpp \
    ../../jsonsyntaxhighlighter.cpp \
    ../../mainwindow.cpp \
    ../../preferences/preferences.cpp \
    ../../preferences/preferencesdialog.cpp \
    ../../qjsondiff.cpp \
    ../../qjsoncomparelist.cpp \
    ../../jsonrulecompare.cpp \
    ../../jsonrulecompare_v2.cpp \
    ../../rulecomparecli.cpp \
    ../../qjsonitem.cpp \
    ../../qjsonmodel.cpp \
    ../../qjsoncontainer.cpp \
    ../../update/download.cpp \
    ../../update/releasecheck.cpp \
    ../../update/updater.cpp

HEADERS += \
    ../../mainwindow.h \
    ../../apptabs.h \
    ../../commandlineparser.h \
    ../../httprequestconfig.h \
    ../../httprequestconfigwidget.h \
    ../../httprequestconfigdialog.h \
    ../../icons.h \
    ../../jsondiffengine.h \
    ../../jsonitemdelegate.h \
    ../../jsonsyntaxhighlighter.h \
    ../../preferences/preferences.h \
    ../../preferences/preferencesdialog.h \
    ../../preferences/shortcutdelegate.h \
    ../../qjsoncontainer.h \
    ../../qjsondiff.h \
    ../../qjsoncomparelist.h \
    ../../jsonrulecompare.h \
    ../../rulecomparecli.h \
    ../../qjsonitem.h \
    ../../qjsonmodel.h \
    ../../update/download.h \
    ../../update/releasecheck.h \
    ../../update/updater.h

FORMS += \
    ../../mainwindow.ui \
    ../../preferences/preferencesdialog.ui

RESOURCES += ../../qjsontreeview.qrc

LIBS += -lz
