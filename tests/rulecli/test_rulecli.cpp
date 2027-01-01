#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTextStream>

#include "rulecomparecli.h"

class TestRuleCli : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir mDir;
    QString mOut;
    QString mErr;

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

    int run(const QStringList &args)
    {
        mOut.clear();
        mErr.clear();
        QTextStream out(&mOut);
        QTextStream err(&mErr);
        return RuleCompareCli::run(QStringList{"qtjsondiff", "--compare"} + args, out, err);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(mDir.isValid());
        write("rules.json", R"json({"rules":{"default":{"ts(Double)":{"ignoreValue":true}},"strict":{}}})json");
        write("a.json", R"({"ts":1,"v":1})");
        write("a_ts.json", R"({"ts":2,"v":1})");
        write("b.json", R"({"ts":1,"v":2})");
        write("extra.json", R"({"ts":1,"v":1,"x":true})");
        write("broken.json", "{");
    }

    void switchIsFound()
    {
        QVERIFY(RuleCompareCli::wanted(QStringList{"qtjsondiff", "--compare", "a", "b"}));
        QVERIFY(!RuleCompareCli::wanted(QStringList{"qtjsondiff", "a", "b"}));
        // argv[0] is never the switch
        QVERIFY(!RuleCompareCli::wanted(QStringList{"--compare"}));
    }

    void equalFilesExitZero()
    {
        QCOMPARE(run({mDir.filePath("a.json"), mDir.filePath("a.json")}), int(RuleCompareCli::Equal));
        QVERIFY(mOut.startsWith("EQUAL"));
        QVERIFY(mOut.contains("Pairs: 1, equal: 1, different: 0"));
    }

    void differenceExitsOneAndIsPrinted()
    {
        QCOMPARE(run({mDir.filePath("a.json"), mDir.filePath("b.json")}), int(RuleCompareCli::Different));
        QVERIFY2(mOut.contains("DIFFERENT"), qPrintable(mOut));
        QVERIFY2(mOut.contains("#ErrorKey# Values are different: v(Double); json1: 1; json2: 2"), qPrintable(mOut));
    }

    void rulesAreApplied()
    {
        const QString a = mDir.filePath("a.json");
        const QString ts = mDir.filePath("a_ts.json");
        QCOMPARE(run({a, ts}), int(RuleCompareCli::Different));
        QCOMPARE(run({"--rules", mDir.filePath("rules.json"), a, ts}), int(RuleCompareCli::Equal));
        // a named rule set replaces the default one
        QCOMPARE(run({"--rules", mDir.filePath("rules.json"), "--rule-set", "strict", a, ts}),
                 int(RuleCompareCli::Different));
        QVERIFY(mOut.contains("(rule set: strict)"));
    }

    void keysMissingOnTheLeftNeedTheSwap()
    {
        const QString a = mDir.filePath("a.json");
        const QString extra = mDir.filePath("extra.json");
        QCOMPARE(run({a, extra}), int(RuleCompareCli::Different));
        QVERIFY2(mOut.contains("$ErrorKey$ No such key in json1 response: x(Bool)"), qPrintable(mOut));
        // one way: the extra key is still seen by the object size, but not named
        QCOMPARE(run({"--one-way", a, extra}), int(RuleCompareCli::Different));
        QVERIFY(!mOut.contains("$ErrorKey$"));
        QVERIFY2(mOut.contains("#ErrorKey# Object size is different: (root); json1: 2; json2: 3"), qPrintable(mOut));
    }

    void foldersArePairedByRelativePath()
    {
        write("left/same.json", R"({"a":1})");
        write("right/same.json", R"({"a":1})");
        write("left/sub/changed.json", R"({"a":1})");
        write("right/sub/changed.json", R"({"a":2})");
        write("left/onlyleft.json", "{}");
        write("right/onlyright.json", "{}");
        write("right/notes.txt", "not json, not compared");

        const QList<RuleCompareCli::Pair> pairs =
            RuleCompareCli::pairFolders(mDir.filePath("left"), mDir.filePath("right"));
        QStringList names;
        for (const auto &p : pairs)
            names << p.name;
        QCOMPARE(names, (QStringList{"onlyleft.json", "onlyright.json", "same.json", "sub/changed.json"}));
        QVERIFY(pairs.at(0).right.isEmpty());
        QVERIFY(pairs.at(1).left.isEmpty());

        QCOMPARE(run({mDir.filePath("left"), mDir.filePath("right")}), int(RuleCompareCli::Different));
        QVERIFY(mOut.contains("ONLY LEFT  onlyleft.json"));
        QVERIFY(mOut.contains("ONLY RIGHT onlyright.json"));
        QVERIFY(mOut.contains("EQUAL      same.json"));
        QVERIFY(mOut.contains("DIFFERENT  sub/changed.json"));
        QVERIFY(mOut.contains("Pairs: 4, equal: 1, different: 1, missing: 2, errors: 0"));
    }

    void relativeFoldersArePairedToo()
    {
        write("rel/l/a.json", R"({"a":1})");
        write("rel/r/a.json", R"({"a":1})");
        write("rel/l/sub/b.json", R"({"b":1})");
        write("rel/r/sub/b.json", R"({"b":2})");
        const QString before = QDir::currentPath();
        QVERIFY(QDir::setCurrent(mDir.filePath("rel")));
        const int code = run({"l", "r"});
        QDir::setCurrent(before);
        QCOMPARE(code, int(RuleCompareCli::Different));
        QVERIFY2(mOut.contains("EQUAL      a.json"), qPrintable(mOut));
        QVERIFY2(mOut.contains("DIFFERENT  sub/b.json"), qPrintable(mOut));
        QVERIFY2(mOut.contains("missing: 0"), qPrintable(mOut));
    }

    void pairListFile()
    {
        write("pairs.txt", "# left\tright\n\na.json\ta_ts.json\n" + mDir.filePath("a.json").toUtf8()
                               + "\ta.json\n");
        QCOMPARE(run({"--rules", mDir.filePath("rules.json"), "--pairs", mDir.filePath("pairs.txt")}),
                 int(RuleCompareCli::Equal));
        QVERIFY2(mOut.contains("Pairs: 2, equal: 2"), qPrintable(mOut));

        write("badpairs.txt", "a.json b.json\n");
        QCOMPARE(run({"--pairs", mDir.filePath("badpairs.txt")}), int(RuleCompareCli::Error));
        QVERIFY(mErr.contains("badpairs.txt:1"));
    }

    void jsonOutput()
    {
        QCOMPARE(run({"--format", "json", mDir.filePath("a.json"), mDir.filePath("b.json")}),
                 int(RuleCompareCli::Different));
        QJsonParseError e;
        const QJsonObject root = QJsonDocument::fromJson(mOut.toUtf8(), &e).object();
        QCOMPARE(e.error, QJsonParseError::NoError);
        const QJsonObject pair = root.value("pairs").toArray().at(0).toObject();
        QCOMPARE(pair.value("status").toString(), QStringLiteral("different"));
        QCOMPARE(pair.value("differences").toArray().size(), 2); // once per direction
        QCOMPARE(root.value("summary").toObject().value("different").toInt(), 1);
    }

    void quietPrintsNothing()
    {
        QCOMPARE(run({"-q", mDir.filePath("a.json"), mDir.filePath("b.json")}), int(RuleCompareCli::Different));
        QVERIFY(mOut.isEmpty());
    }

    void errorsExitTwo()
    {
        const QString a = mDir.filePath("a.json");
        QCOMPARE(run({a, mDir.filePath("broken.json")}), int(RuleCompareCli::Error));
        QVERIFY(mOut.contains("ERROR"));
        QCOMPARE(run({a, mDir.filePath("absent.json")}), int(RuleCompareCli::Error));
        QCOMPARE(run({a}), int(RuleCompareCli::Error));
        QCOMPARE(run({a, mDir.filePath("left")}), int(RuleCompareCli::Error));
        QCOMPARE(run({"--rules", mDir.filePath("broken.json"), a, a}), int(RuleCompareCli::Error));
        QCOMPARE(run({"--rules", mDir.filePath("rules.json"), "--rule-set", "nope", a, a}),
                 int(RuleCompareCli::Error));
        QVERIFY(mErr.contains("nope"));
        QCOMPARE(run({"--format", "xml", a, a}), int(RuleCompareCli::Error));
        QCOMPARE(run({"--no-such-option", a, a}), int(RuleCompareCli::Error));
    }

    void rulesVersion2()
    {
        write("rules2.json", R"json({"version":2,"rules":{"default":{"ts":{"ignoreValue":true,"description":"time"}}}})json");
        const QString a = mDir.filePath("a.json");
        const QString ts = mDir.filePath("a_ts.json");
        const QString b = mDir.filePath("b.json");
        QCOMPARE(run({"--rules", mDir.filePath("rules2.json"), a, b}), int(RuleCompareCli::Different));
        // one pass, no marks, no type in the path
        QVERIFY2(mOut.contains("    Values are different: v; json1: 1; json2: 2\n"), qPrintable(mOut));
        QVERIFY(!mOut.contains("ErrorKey"));
        QCOMPARE(run({"--rules", mDir.filePath("rules2.json"), a, ts}), int(RuleCompareCli::Equal));
        QVERIFY(!mOut.contains("Ignored"));
        QCOMPARE(run({"--rules", mDir.filePath("rules2.json"), "--show-ignored", a, ts}), int(RuleCompareCli::Equal));
        QVERIFY2(mOut.contains("Ignored (ignoreValue): Values are different: ts; json1: 1; json2: 2 [time]"), qPrintable(mOut));
        QCOMPARE(run({"--rules", mDir.filePath("rules2.json"), "--show-ignored", "--format", "json", a, ts}),
                 int(RuleCompareCli::Equal));
        QCOMPARE(QJsonDocument::fromJson(mOut.toUtf8()).object().value("pairs").toArray().at(0).toObject()
                     .value("ignored").toArray().size(), 1);
    }

    void helpExitsZero()
    {
        QCOMPARE(run({"--help"}), int(RuleCompareCli::Equal));
        QVERIFY(mOut.contains("--rules"));
        QVERIFY(mOut.contains("--pairs"));
    }
};

QTEST_GUILESS_MAIN(TestRuleCli)
#include "test_rulecli.moc"
