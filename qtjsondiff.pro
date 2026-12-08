#-------------------------------------------------
#
# Project created by QtCreator 2017-04-27T12:05:13
#
#-------------------------------------------------

QT       += core gui network

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = qtjsondiff
TRANSLATIONS = ./translations/$${TARGET}_en_US.ts ./translations/$${TARGET}_uk_UA.ts
TEMPLATE = app

CONFIG += c++17
CONFIG += openssl-linked
CONFIG += lrelease
# do not show qDebug() messages in release builds
CONFIG(release, debug|release):DEFINES += QT_NO_DEBUG_OUTPUT

QMAKE_CXXFLAGS += -Wno-implicit-fallthrough

SOURCES += main.cpp\
    apptabs.cpp \
    commandlineparser.cpp \
    httprequestconfig.cpp \
    httprequestconfigwidget.cpp \
    httprequestconfigdialog.cpp \
    icons.cpp \
    jsondiffengine.cpp \
    jsonrulecompare.cpp \
    jsonrulecompare_v2.cpp \
    rulecomparecli.cpp \
    jsonitemdelegate.cpp \
    jsonsyntaxhighlighter.cpp \
    mainwindow.cpp \
    preferences/preferences.cpp \
    preferences/preferencesdialog.cpp \
    qjsondiff.cpp \
    qjsoncomparelist.cpp \
    qjsonitem.cpp \
    qjsonmodel.cpp \
    qjsoncontainer.cpp \
    update/download.cpp \
    update/releasecheck.cpp \
    update/updater.cpp

HEADERS  += mainwindow.h \
    apptabs.h \
    commandlineparser.h \
    httprequestconfig.h \
    httprequestconfigwidget.h \
    httprequestconfigdialog.h \
    icons.h \
    jsondiffengine.h \
    jsonrulecompare.h \
    rulecomparecli.h \
    jsonitemdelegate.h \
    jsonsyntaxhighlighter.h \
    preferences/preferences.h \
    preferences/preferencesdialog.h \
    preferences/shortcutdelegate.h \
    qjsoncontainer.h \
    qjsondiff.h \
    qjsoncomparelist.h \
    qjsonitem.h \
    qjsonmodel.h \
    update/download.h \
    update/releasecheck.h \
    update/updater.h

FORMS    += mainwindow.ui \
    preferences/preferencesdialog.ui

# A build for a release knows which it is (CI sets it), so it can tell when there is a newer one
RELEASE_TAG = $$(QTJSONDIFF_RELEASE_TAG)
!isEmpty(RELEASE_TAG): DEFINES += QTJSONDIFF_RELEASE_TAG=\\\"$$RELEASE_TAG\\\"

LIBS += -lz
win32:RC_FILE = myapp.rc
macx:RC_FILE = computer.icns

DISTFILES +=

RESOURCES += \
    qjsontreeview.qrc

binary.files += $$TARGET
binary.path = /usr/bin
translations.files += ./translations/$$files(*.qm/*.qm,true)
translations.path = /usr/share/$$TARGET
icon.files += images/qtjsondiff.png
icon.path += /usr/share/icons/hicolor/scalable/apps
desktop.files += $${TARGET}.desktop
desktop.path += /usr/share/applications/
metainfo.files += io.github.coozoo.qtjsondiff.metainfo.xml
metainfo.path = /usr/share/metainfo
INSTALLS += binary translations icon desktop metainfo

# Tests are opt-in: pass `CONFIG+=tests` to qmake to add the `check`
# target. Release builds (build_all.yml) never set it, so the generated
# Makefile has no check rule and no tests/-related references at all.
#
# Tests build into a shadow subdir under the current Makefile dir
# ($$OUT_PWD). For a shadow build like build/Desktopqt6-Debug that puts
# them under build/Desktopqt6-Debug/tests-shadow. Source path comes from
# $$PWD (the directory of this .pro file).
tests {
    check.commands = \
        mkdir -p $$OUT_PWD/tests-shadow && \
        cd $$OUT_PWD/tests-shadow && \
        $(QMAKE) $$PWD/tests/tests.pro && \
        $(MAKE) && \
        QT_QPA_PLATFORM=offscreen ./conversions/tst_json_conversions && \
        QT_QPA_PLATFORM=offscreen ./compare/tst_compare && \
        QT_QPA_PLATFORM=offscreen ./engine/tst_engine && \
        QT_QPA_PLATFORM=offscreen ./search/tst_search && \
        QT_QPA_PLATFORM=offscreen ./httprequest/tst_httprequest && \
        QT_QPA_PLATFORM=offscreen ./mainwindow/tst_mainwindow && \
        QT_QPA_PLATFORM=offscreen ./cli/tst_cli && \
        ./rulecompare/tst_rulecompare && \
        ./rulesv2/tst_rulesv2 && \
        ./rulecli/tst_rulecli && \
        QT_QPA_PLATFORM=offscreen ./comparelist/tst_comparelist && \
        ./releasecheck/tst_releasecheck

    QMAKE_EXTRA_TARGETS += check
}
