#include <QtTest>
#include <QSignalSpy>
#include <QTableView>
#include <QTemporaryDir>
#include <QToolButton>

#include "qjsoncomparelist.h"
#include "qjsoncontainer.h"
#include "qjsondiff.h"
#include "qjsonmodel.h"

class TestCompareList : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir mDir;

    QString write(const QString &name, const QByteArray &text)
    {
        const QString path = mDir.filePath(name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            qFatal("cannot write %s", qPrintable(path));
        f.write(text);
        return path;
    }

    static QJsonObject tsRules()
    {
        return QJsonDocument::fromJson(
                   R"json({"default":{"ts(Double)":{"ignoreValue":true}},"strict":{}})json").object();
    }

    static void select(QJsonCompareList &list, int row)
    {
        QTableView *table = list.parentWidget()->findChild<QTableView *>();
        table->selectRow(row);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(mDir.isValid());
        QStandardPaths::setTestModeEnabled(true);
    }

    void addItemTellsTheResult()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        QVERIFY(!list->addItem("same", QString(), R"({"a":1})", R"({"a":1})"));
        QVERIFY(list->addItem("changed", QString(), R"({"a":1})", R"({"a":2})"));
        QCOMPARE(list->count(), 2);
        QVERIFY(!list->isDifferent(0));
        QVERIFY(list->isDifferent(1));
        // both passes, as qtgwclient's list did (swap on)
        QCOMPARE(list->differences(1), (QStringList{
                     "#ErrorKey# Values are different: a(Double); json1: 1; json2: 2",
                     "$ErrorKey$ Values are different: a(Double); json2: 2; json1: 1"}));
        list->setSwapCompare(false);
        QCOMPARE(list->differences(1).size(), 1);
        QVERIFY(list->differences(7).isEmpty());
    }

    void changingRulesComparesAgain()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        QVERIFY(list->addItem("ts", QString(), R"({"ts":1,"v":1})", R"({"ts":2,"v":1})"));
        QVERIFY(!list->hasRules());

        QSignalSpy changed(list, &QJsonCompareList::rulesChanged);
        list->setRules(tsRules(), "my.json");
        QCOMPARE(changed.count(), 1);
        QVERIFY(!list->isDifferent(0));
        QCOMPARE(list->ruleSetUsed(0), QStringLiteral("default"));

        list->setRuleSet("strict");
        QVERIFY(list->isDifferent(0));
        QCOMPARE(list->ruleSetUsed(0), QStringLiteral("strict"));
        list->setRuleSet("not there");
        QCOMPARE(list->ruleSet(), QStringLiteral("strict"));
        list->setRuleSet(QString());
        QVERIFY(!list->isDifferent(0));

        list->resetRules();
        QVERIFY(!list->hasRules());
        QVERIFY(list->isDifferent(0));
        QVERIFY(list->rulesPath().isEmpty());
        QCOMPARE(changed.count(), 4);
    }

    void forcedRuleSetDropsWhenRulesLoseIt()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        list->setRules(tsRules());
        list->setRuleSet("strict");
        list->setRules(QJsonObject{{"default", QJsonObject()}});
        QVERIFY(list->ruleSet().isEmpty());
    }

    void rulesFileErrorsKeepTheRules()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        const QString good = write("rules.json", R"json({"rules":{"default":{"ts(Double)":{"ignoreValue":true}}}})json");
        QVERIFY(list->loadRulesFile(good).isEmpty());
        QCOMPARE(list->rulesPath(), good);
        const QString error = list->loadRulesFile(write("broken.json", "{"));
        QVERIFY(!error.isEmpty());
        QCOMPARE(list->rulesPath(), good);
        QVERIFY(list->hasRules());
    }

    void defaultRulesComeFromTheConfigFolder()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        QVERIFY(list->loadDefaultRules("qtjsondiff-test-nothing-here").isEmpty());
        QVERIFY(!list->hasRules());

        const QString folder = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                               + "/qtjsondiff-test-rules";
        QDir().mkpath(folder);
        QFile f(folder + "/comparerules.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"json({"rules":{"default":{}}})json");
        f.close();
        QCOMPARE(list->loadDefaultRules("qtjsondiff-test-rules"), f.fileName());
        QVERIFY(list->hasRules());
        QFile::remove(f.fileName());
    }

    void maxRowsDropsTheOldest()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        for (int i = 0; i < 5; ++i)
            list->addItem(QString::number(i), QString(), "{}", QString("{\"a\":%1}").arg(i));
        list->setMaxRows(3);
        QCOMPARE(list->count(), 3);
        list->addItem("5", QString(), "{}", "{}");
        QCOMPARE(list->count(), 3);
        QVERIFY(!list->isDifferent(2));
        list->clear();
        QCOMPARE(list->count(), 0);
    }

    void selectionGivesThePair()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        list->addItem("one", QString(), R"({"a":1})", R"({"a":2})");
        list->addItem("two", QString(), R"({"b":1})", R"({"b":1})");
        QVERIFY(list->getJson1().isEmpty());
        QSignalSpy selected(list, &QJsonCompareList::data_selectionChanged);
        select(*list, 1);
        QCOMPARE(selected.count(), 1);
        QCOMPARE(list->getJson1(), QStringLiteral(R"({"b":1})"));
        QCOMPARE(list->getJson2(), QStringLiteral(R"({"b":1})"));
        QCOMPARE(list->diffView()->left_cont->getJsonModel()->getJsonDocument(),
                 QJsonDocument::fromJson(R"({"b":1})"));
    }

    void foldersArePaired()
    {
        write("l/same.json", R"({"a":1})");
        write("r/same.json", R"({"a":1})");
        write("l/diff.json", R"({"a":1})");
        write("r/diff.json", R"({"a":2})");
        write("l/onlyleft.json", "{}");
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        list->addFolders(mDir.filePath("l"), mDir.filePath("r"));
        QCOMPARE(list->count(), 3);
        // sorted: diff.json, onlyleft.json, same.json
        QVERIFY(list->isDifferent(0));
        QVERIFY(list->isDifferent(1));
        QCOMPARE(list->differences(1), QStringList{"Only in the left folder"});
        QVERIFY(!list->isDifferent(2));
        // a missing side stays missing after the rules change
        list->setRules(tsRules());
        QCOMPARE(list->differences(1), QStringList{"Only in the left folder"});
    }

    void addFilesReadsBoth()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        list->addFiles(write("x1.json", R"({"x":1})"), write("x2.json", R"({"x":1})"));
        QCOMPARE(list->count(), 1);
        QVERIFY(!list->isDifferent(0));
    }

    void logOnlyWhenEnabled()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        list->setLogDir(mDir.filePath("logs"));
        QVERIFY(!list->isLogEnabled());
        list->addItem("not logged", QString(), "{}", R"({"a":1})");
        QVERIFY(!QFile::exists(list->logFilePath()));
        list->setLogEnabled(true);
        list->addItem("equal, not logged", QString(), "{}", "{}");
        list->addItem("logged", QString(), "{}", R"({"a":1})");
        QFile f(list->logFilePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        QVERIFY(text.contains("logged"));
        QVERIFY(!text.contains("not logged"));
        QVERIFY(text.contains("$ErrorKey$ No such key in json1 response: a(Double)"));
    }

    void rulesBarToggles()
    {
        QWidget page;
        auto *list = new QJsonCompareList(&page);
        page.show();
        QToolButton *button = page.findChild<QToolButton *>("rules_toolButton");
        QVERIFY(button);
        QCOMPARE(button->text(), QStringLiteral("No rules"));
        QVERIFY(!list->isRulesBarVisible());
        button->click();
        QVERIFY(list->isRulesBarVisible());
        list->setRulesBarVisible(false);
        QVERIFY(!button->isChecked());
        list->setRules(tsRules(), "/x/my.json");
        QCOMPARE(button->text(), QStringLiteral("Rules: my.json (auto)"));
        QVERIFY(button->font().bold());
        list->setRuleSet("strict");
        QCOMPARE(button->text(), QStringLiteral("Rules: my.json (strict)"));
    }
};

QTEST_MAIN(TestCompareList)
#include "test_comparelist.moc"
