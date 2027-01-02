#include <QtTest>
#include <QJsonDocument>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

#include "mainwindow.h"
#include "qjsoncomparelist.h"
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

    void pinnedTabsStay()
    {
        MainWindow w;
        AppTabs *t = w.tabs();
        QCOMPARE(t->pinnedCount(), 2);
        QVERIFY(t->isPinned(0));
        QVERIFY(t->isPinned(1));
        QVERIFY(!t->closeTab(0));
        QVERIFY(!t->closeTab(1));
        QVERIFY(!t->renameTab(0, "x"));
        QCOMPARE(tabs(w)->count(), 2);
        QCOMPARE(t->treeAt(0), w.messageJsonCont);
        QCOMPARE(t->diffAt(1), w.differ);
        for (int i = 0; i < 2; ++i)
        {
            QVERIFY(!tabs(w)->tabBar()->tabButton(i, QTabBar::LeftSide));
            QVERIFY(!tabs(w)->tabBar()->tabButton(i, QTabBar::RightSide));
        }
    }

    void addedTabsCanBeRenamedAndClosed()
    {
        MainWindow w;
        AppTabs *t = w.tabs();
        const int tree = t->addTab(AppTabs::Kind::Tree);
        const int diff = t->addTab(AppTabs::Kind::Diff, "Mine");
        QCOMPARE(tree, 2);
        QCOMPARE(diff, 3);
        QVERIFY(t->treeAt(tree));
        QVERIFY(!t->diffAt(tree));
        QVERIFY(t->diffAt(diff));
        QCOMPARE(tabs(w)->tabText(tree), QStringLiteral("Tree 2"));
        QCOMPARE(tabs(w)->tabText(diff), QStringLiteral("Mine"));
        QCOMPARE(t->trees().size(), 2);
        QCOMPARE(t->diffs().size(), 2);
        QVERIFY(t->renameTab(tree, "  Renamed "));
        QCOMPARE(tabs(w)->tabText(tree), QStringLiteral("Renamed"));
        QVERIFY(!t->renameTab(tree, "   "));
        QVERIFY(t->closeTab(tree));
        QCOMPARE(tabs(w)->count(), 3);
        QCOMPARE(tabs(w)->tabText(2), QStringLiteral("Mine"));
        QVERIFY(!t->closeTab(7));
    }

    // Qt's own close button paints nothing on tabs at the side
    void addedTabsHaveACloseButtonAtTheSide()
    {
        MainWindow w;
        tabs(w)->setTabPosition(QTabWidget::East);
        AppTabs *t = w.tabs();
        const int list = t->addTab(AppTabs::Kind::List);
        QTabBar *bar = tabs(w)->tabBar();
        QToolButton *button = nullptr;
        for (QTabBar::ButtonPosition side : {QTabBar::LeftSide, QTabBar::RightSide})
            if (auto *b = qobject_cast<QToolButton *>(bar->tabButton(list, side)))
                button = b;
        QVERIFY(button);
        QVERIFY(!button->icon().isNull());
        t->addTab(AppTabs::Kind::Tree);
        button->click();
        QCOMPARE(tabs(w)->count(), 3);
        QVERIFY(t->treeAt(2));
    }

    void editModeReachesAddedTabs()
    {
        MainWindow w;
        const int diff = w.tabs()->addTab(AppTabs::Kind::Diff);
        QVERIFY(!w.tabs()->diffAt(diff)->isDiffEditable());
        PREF_INST->editableDiffView = true;
        emit PREF_INST->editModeChanged();
        QVERIFY(w.tabs()->diffAt(diff)->isDiffEditable());
        QVERIFY(w.differ->isDiffEditable());
        PREF_INST->editableDiffView = false;
        emit PREF_INST->editModeChanged();
        QVERIFY(!w.tabs()->diffAt(diff)->isDiffEditable());
    }

    void addedTabsComeBackAfterRestart()
    {
        {
            MainWindow w;
            w.show();
            AppTabs *t = w.tabs();
            const int tree = t->addTab(AppTabs::Kind::Tree, "My tree");
            t->treeAt(tree)->loadJsonFile(mRight);
            const int diff = t->addTab(AppTabs::Kind::Diff, "My diff");
            t->diffAt(diff)->loadLeftJsonFile(mRight);
            t->diffAt(diff)->loadRightJsonFile(mTree);
            tabs(w)->setCurrentIndex(diff);
            w.close();
        }
        {
            MainWindow w;
            QCOMPARE(tabs(w)->count(), 4);
            QCOMPARE(tabs(w)->tabText(2), QStringLiteral("My tree"));
            QCOMPARE(tabs(w)->tabText(3), QStringLiteral("My diff"));
            QCOMPARE(tabs(w)->currentIndex(), 3);
            w.loadLastPathsIfEnabled();
            QCOMPARE(doc(w.tabs()->treeAt(2)), QJsonDocument::fromJson(R"({"side":"right"})"));
            QCOMPARE(doc(w.tabs()->diffAt(3)->left_cont), QJsonDocument::fromJson(R"({"side":"right"})"));
            QCOMPARE(doc(w.tabs()->diffAt(3)->right_cont), QJsonDocument::fromJson(R"({"tree":1})"));
            // the pinned tabs still restore from their own keys
            QCOMPARE(doc(w.messageJsonCont), QJsonDocument::fromJson(R"({"tree":1})"));

            // back to the two tabs for the tests after this one
            w.show();
            QVERIFY(w.tabs()->closeTab(3));
            QVERIFY(w.tabs()->closeTab(2));
            tabs(w)->setCurrentIndex(1);
            w.close();
        }
        QSettings s;
        QCOMPARE(s.beginReadArray("Tabs/extra"), 0);
        s.endArray();
    }

    void tabKindsOfNewerVersionsAreSkipped()
    {
        {
            QSettings s;
            s.beginWriteArray("Tabs/extra");
            s.setArrayIndex(0);
            s.setValue("kind", "somethingNew");
            s.setValue("title", "Future");
            s.setArrayIndex(1);
            s.setValue("kind", "tree");
            s.setValue("title", "Known");
            s.endArray();
        }
        MainWindow w;
        QCOMPARE(tabs(w)->count(), 3);
        QCOMPARE(tabs(w)->tabText(2), QStringLiteral("Known"));
        QVERIFY(w.tabs()->closeTab(2));
        QSettings s;
        s.remove("Tabs/extra");
    }

    void diffGoesToACompareList()
    {
        MainWindow w;
        AppTabs *t = w.tabs();
        QCOMPARE(t->addDiffToList(0), -1); // the tree tab is not a diff
        w.differ->loadLeftJsonFile(mLeft);
        w.differ->loadRightJsonFile(mRight);
        const int list = t->addDiffToList(1);
        QCOMPARE(list, 2);
        QVERIFY(t->listAt(list));
        QCOMPARE(t->listAt(list)->count(), 1);
        QVERIFY(t->listAt(list)->isDifferent(0));
        // the next one goes to the same list
        QCOMPARE(t->addDiffToList(1), list);
        QCOMPARE(t->listAt(list)->count(), 2);
        QCOMPARE(tabs(w)->count(), 3);
        QVERIFY(t->closeTab(list));
    }

    void compareListSetupComesBack()
    {
        const QString rules = writeJson("rules.json",
            R"json({"rules":{"default":{"side(String)":{"ignoreValue":true}},"other":{}}})json");
        {
            MainWindow w;
            w.show();
            const int index = w.tabs()->addTab(AppTabs::Kind::List, "Checks");
            QJsonCompareList *list = w.tabs()->listAt(index);
            QVERIFY(list->loadRulesFile(rules).isEmpty());
            list->setRuleSet("other");
            list->setRulesBarVisible(true);
            list->setLogEnabled(true);
            w.close();
        }
        {
            MainWindow w;
            QCOMPARE(tabs(w)->count(), 3);
            QCOMPARE(tabs(w)->tabText(2), QStringLiteral("Checks"));
            QJsonCompareList *list = w.tabs()->listAt(2);
            QVERIFY(list);
            QCOMPARE(list->rulesPath(), rules);
            QCOMPARE(list->ruleSet(), QStringLiteral("other"));
            QVERIFY(list->isRulesBarVisible());
            QVERIFY(list->isLogEnabled());
            QVERIFY(list->hasRules());
            w.show();
            QVERIFY(w.tabs()->closeTab(2));
            w.close();
        }
    }

    void unsavedRulesAskBeforeClosing()
    {
        MainWindow w;
        w.show();
        const int index = w.tabs()->addTab(AppTabs::Kind::List);
        QJsonCompareList *list = w.tabs()->listAt(index);
        QCOMPARE(list->newRulesVersion(), 2); // the app makes version 2 rules
        list->addItem("x", QString(), R"({"a":1})", R"({"a":2})");
        QVERIFY(list->addRule("a", "ignoreValue"));

        const auto answer = [](QMessageBox::StandardButton button) {
            QTimer::singleShot(0, [button]() {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                box->button(button)->click();
            });
        };
        answer(QMessageBox::Cancel);
        QVERIFY(!w.close());
        QVERIFY(w.isVisible());

        answer(QMessageBox::Discard);
        QVERIFY(w.close());
        QSettings s;
        s.remove("Tabs/extra");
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
