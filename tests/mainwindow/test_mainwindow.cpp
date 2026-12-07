#include <QtTest>
#include <QJsonDocument>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>

#include "mainwindow.h"
#include "preferences/preferences.h"

/*
 * Settings written by earlier versions of the app (the two fixed tabs:
 * the single tree and the diff) must restore the same way after the tab
 * work. The keys below are the ones those versions write; don't rename
 * them here, a renamed key is a broken upgrade for every user.
 */
class TestMainWindow : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir mDir;
    QString mTree;
    QString mLeft;
    QString mRight;

    QString writeJson(const QString &name, const QByteArray &json)
    {
        const QString path = mDir.filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            qFatal("cannot write %s", qPrintable(path));
        f.write(json);
        return path;
    }

    static QTabWidget *tabs(MainWindow &w)
    {
        return w.findChild<QTabWidget *>(QStringLiteral("tabWidget"));
    }

    static QJsonDocument doc(QJsonContainer *c)
    {
        return c->getJsonModel()->getJsonDocument();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(mDir.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, mDir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("ini"));
        QCoreApplication::setApplicationName(QStringLiteral("qtjsondiff"));

        mTree = writeJson(QStringLiteral("tree.json"), R"({"tree":1})");
        mLeft = writeJson(QStringLiteral("left.json"), R"({"side":"left"})");
        mRight = writeJson(QStringLiteral("right.json"), R"({"side":"right"})");

        // An ini as the released versions leave it. Must be written before
        // the Preferences singleton is first touched: it reads once.
        QSettings s;
        s.setValue("active_tab_index", 1);
        s.setValue("tabs_position", int(QTabWidget::North));
        s.setValue("Saved_Paths/restore_on_start", true);
        s.setValue("Saved_Paths/json_container_path", mTree);
        s.setValue("Saved_Paths/differ_left_path", mLeft);
        s.setValue("Saved_Paths/differ_right_path", mRight);
        s.setValue("Compare/match_key", "id");
        s.setValue("Compare/array_overlay", true);
        s.setValue("Compare/mode", 1);
        s.sync();
        QCOMPARE(s.status(), QSettings::NoError);
    }

    void oldSettingsAreRead()
    {
        QCOMPARE(PREF_INST->activeTabIndex, 1);
        QCOMPARE(PREF_INST->tabsPosition, int(QTabWidget::North));
        QVERIFY(PREF_INST->restoreOnStart);
        QCOMPARE(PREF_INST->matchKey, QStringLiteral("id"));
        QVERIFY(PREF_INST->arrayOverlay);
        QCOMPARE(PREF_INST->compareMode, 1);
    }

    void twoFixedTabsComeBack()
    {
        MainWindow w;
        QTabWidget *t = tabs(w);
        QVERIFY(t);
        QVERIFY(t->count() >= 2);
        QCOMPARE(t->widget(0)->objectName(), QStringLiteral("jsonview_tab"));
        QCOMPARE(t->widget(1)->objectName(), QStringLiteral("compare_tab"));
        QCOMPARE(t->currentIndex(), 1);
        QCOMPARE(int(t->tabPosition()), int(QTabWidget::North));

        // integrators reach these two directly
        QVERIFY(w.messageJsonCont);
        QVERIFY(w.differ);
        QVERIFY(t->widget(0)->isAncestorOf(w.messageJsonCont));
        QVERIFY(t->widget(1)->isAncestorOf(w.differ));
    }

    void lastPathsRestoreIntoTheFixedTabs()
    {
        MainWindow w;
        w.loadLastPathsIfEnabled();
        QCOMPARE(doc(w.messageJsonCont), QJsonDocument::fromJson(R"({"tree":1})"));
        QCOMPARE(doc(w.differ->left_cont), QJsonDocument::fromJson(R"({"side":"left"})"));
        QCOMPARE(doc(w.differ->right_cont), QJsonDocument::fromJson(R"({"side":"right"})"));
    }

    void oneFileOpensTheTreeTab()
    {
        MainWindow w;
        w.setDisplayMode({mTree});
        QCOMPARE(tabs(w)->currentWidget()->objectName(), QStringLiteral("jsonview_tab"));
        QCOMPARE(doc(w.messageJsonCont), QJsonDocument::fromJson(R"({"tree":1})"));
    }

    void twoFilesOpenTheDiffTab()
    {
        MainWindow w;
        tabs(w)->setCurrentIndex(0);
        w.setDisplayMode({mLeft, mRight});
        QCOMPARE(tabs(w)->currentWidget()->objectName(), QStringLiteral("compare_tab"));
        QCOMPARE(doc(w.differ->left_cont), QJsonDocument::fromJson(R"({"side":"left"})"));
        QCOMPARE(doc(w.differ->right_cont), QJsonDocument::fromJson(R"({"side":"right"})"));
    }

    // Runs last: closing writes the settings back.
    void closeWritesTheSameKeys()
    {
        {
            MainWindow w;
            w.show();
            w.setDisplayMode({mTree});
            tabs(w)->setCurrentIndex(0);
            w.close();
        }
        QSettings s;
        QCOMPARE(s.value("active_tab_index").toInt(), 0);
        QCOMPARE(s.value("Saved_Paths/json_container_path").toString(), mTree);
        QCOMPARE(s.value("Saved_Paths/differ_left_path").toString(), mLeft);
        QCOMPARE(s.value("Saved_Paths/differ_right_path").toString(), mRight);
        QCOMPARE(s.value("Saved_Paths/restore_on_start").toBool(), true);
        QCOMPARE(s.value("Compare/match_key").toString(), QStringLiteral("id"));
        QVERIFY(s.contains("Saved_Paths/json_container_curl"));
        QVERIFY(s.contains("Saved_Paths/differ_left_curl"));
        QVERIFY(s.contains("Saved_Paths/differ_right_curl"));
    }
};

QTEST_MAIN(TestMainWindow)
#include "test_mainwindow.moc"
