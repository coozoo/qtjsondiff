#include <QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "jsonrulecompare.h"

/*
 * Rules version 2 ("version": 2 in the rules file). Version 1 has its
 * own tests (tests/rulecompare) and must not change.
 */
class TestRulesV2 : public QObject
{
    Q_OBJECT

private:
    struct Result
    {
        QStringList diffs;
        QStringList paths;
        QStringList ignored;
        bool different = false;
    };

    // json1 vs json2 with rule set "t" given as JSON text (the whole "rules" object).
    static Result run(const QString &json1, const QString &json2, const QString &rules = "{}",
                      const QString &set = "t", bool bothWays = true)
    {
        JsonRuleCompare c;
        c.setrulesVersion(2);
        c.setjsonCompareRulesObj(QJsonDocument::fromJson(rules.toUtf8()).object());
        c.setfilterRule(set);
        c.setenableSwapCompare(bothWays);
        c.setjsontemplate1(json1);
        c.setjsontemplate2(json2);
        c.start();
        return Result{c.getdifflist(), c.getdiffpaths(), c.getignoredlist(), c.getresult()};
    }

private slots:
    void pathsHaveNoTypesAndNothingRepeats()
    {
        const Result r = run(R"({"a":{"b":1},"l":[1,{"c":"x"}]})", R"({"a":{"b":2},"l":[1,{"c":"y"}]})");
        QCOMPARE(r.diffs, (QStringList{"Values are different: a.b; json1: 1; json2: 2",
                                       "Values are different: l[1].c; json1: x; json2: y"}));
        QCOMPARE(r.paths, (QStringList{"a.b", "l[1].c"}));
        QVERIFY(r.different);
    }

    void equalIsEqual()
    {
        const Result r = run(R"({"a":[1,{"b":null}]})", R"({"a":[1,{"b":null}]})");
        QVERIFY(r.diffs.isEmpty());
        QVERIFY(!r.different);
    }

    void missingKeysOnBothSidesOnceEach()
    {
        const Result r = run(R"({"a":1,"x":1})", R"({"a":1,"y":1})");
        QCOMPARE(r.diffs, (QStringList{"No such key in json2: x", "No such key in json1: y"}));
        QCOMPARE(r.paths, (QStringList{"x", "y"}));
        const Result oneWay = run(R"({"a":1,"x":1})", R"({"a":1,"y":1})", "{}", "t", false);
        QCOMPARE(oneWay.diffs, QStringList{"No such key in json2: x"});
    }

    void rootArrayPaths()
    {
        const Result r = run(R"([{"data":{"v":1}}])", R"([{"data":{"v":2}}])");
        QCOMPARE(r.paths, QStringList{"[0].data.v"});
    }

    void typeDifferenceAtTheRoot()
    {
        const Result r = run(R"({"a":1})", R"([1])");
        QCOMPARE(r.diffs, QStringList{"Types are different: (root); json1: Object; json2: Array"});
        QCOMPARE(r.paths, QStringList{QString()});
    }

    void oneCanBeNullRuleCoversBothDirections()
    {
        const QString rules = R"json({"t":{"ts":{"canBeNull":true}}})json";
        QVERIFY(run(R"({"ts":5})", R"({"ts":null})", rules).diffs.isEmpty());
        QVERIFY(run(R"({"ts":null})", R"({"ts":5})", rules).diffs.isEmpty());
        QCOMPARE(run(R"({"ts":"5"})", R"({"ts":true})", rules).diffs,
                 QStringList{"Types are different: ts; json1: String; json2: Bool"});
        const Result r = run(R"({"ts":5})", R"({"ts":null})", rules);
        QCOMPARE(r.ignored, QStringList{"Ignored (canBe): Types are different: ts; json1: Double; json2: Null"});
    }

    void containerRulesReachEverythingInside()
    {
        const QString values = R"json({"t":{"meta":{"ignoreValue":true}}})json";
        QVERIFY(run(R"({"meta":{"a":1,"b":{"c":"x"}},"v":1})", R"({"meta":{"a":2,"b":{"c":"y"}},"v":1})",
                    values).diffs.isEmpty());
        // ignoreValue does not hide missing keys
        QCOMPARE(run(R"({"meta":{"a":1}})", R"({"meta":{}})", values).diffs,
                 QStringList{"No such key in json2: meta.a"});
        const QString existence = R"json({"t":{"meta":{"ignoreExistence":true}}})json";
        QVERIFY(run(R"({"meta":{"a":1}})", R"({"meta":{"b":2}})", existence).diffs.isEmpty());
        QVERIFY(run(R"({"meta":{"a":1},"v":1})", R"({"v":1})", existence).diffs.isEmpty());
    }

    void skipHidesTheSubtree()
    {
        const Result r = run(R"({"m":{"a":1},"v":1})", R"({"m":[1,2],"v":2})",
                             R"json({"t":{"m":{"skip":true,"description":"noise"}}})json");
        QCOMPARE(r.diffs, QStringList{"Values are different: v; json1: 1; json2: 2"});
        QCOMPARE(r.ignored, QStringList{"Ignored (skip): m [noise]"});
    }

    void wildcards()
    {
        const QString json1 = R"({"list":[{"ts":1,"id":1},{"ts":2,"id":2}],"o":{"p":{"ts":1},"q":{"ts":1}}})";
        const QString json2 = R"({"list":[{"ts":7,"id":1},{"ts":8,"id":3}],"o":{"p":{"ts":5},"q":{"ts":6}}})";
        QCOMPARE(run(json1, json2, R"json({"t":{"list[x].ts":{"ignoreValue":true},"o.*.ts":{"ignoreValue":true}}})json").paths,
                 QStringList{"list[1].id"});
        // an exact index only matches that element
        QCOMPARE(run(json1, json2, R"json({"t":{"list[0]":{"ignoreValue":true},"o":{"skip":true}}})json").paths,
                 (QStringList{"list[1].id", "list[1].ts"}));
        // * is a key, never an index
        QCOMPARE(run(R"({"l":[1]})", R"({"l":[2]})", R"json({"t":{"l.*":{"ignoreValue":true}}})json").paths,
                 QStringList{"l[0]"});
    }

    void keysWithDotsAreEscaped()
    {
        const QString json1 = R"({"names":{"en.gb":"A","de":"X"}})";
        const QString json2 = R"({"names":{"en.gb":"B","de":"Y"}})";
        const Result plain = run(json1, json2);
        QCOMPARE(plain.paths, (QStringList{"names.de", "names.en\\.gb"}));
        const Result ruled = run(json1, json2, R"json({"t":{"names.en\\.gb":{"ignoreValue":true}}})json");
        QCOMPARE(ruled.paths, QStringList{"names.de"});
    }

    void extendsTakesOtherSets()
    {
        const QString rules = R"json({
            "default":{"ts":{"ignoreValue":true}},
            "event":{"$extends":"default","x":{"skip":true}},
            "loopA":{"$extends":["loopB"],"a":{"ignoreValue":true}},
            "loopB":{"$extends":"loopA","b":{"ignoreValue":true}}})json";
        const QString json1 = R"({"ts":1,"x":1,"v":1})";
        const QString json2 = R"({"ts":2,"x":2,"v":2})";
        QCOMPARE(run(json1, json2, rules, "event").paths, QStringList{"v"});
        QCOMPARE(run(json1, json2, rules, "default").paths, (QStringList{"v", "x"})); // QJsonObject keys are sorted
        // a loop of $extends ends
        QVERIFY(run(R"({"a":1,"b":1})", R"({"a":2,"b":2})", rules, "loopA").diffs.isEmpty());
    }

    void matchByPairsArrayObjectsByKey()
    {
        const QString rules = R"json({"t":{"list":{"matchBy":"id"}}})json";
        QVERIFY(run(R"({"list":[{"id":1,"v":"a"},{"id":2,"v":"b"}]})",
                    R"({"list":[{"id":2,"v":"b"},{"id":1,"v":"a"}]})", rules).diffs.isEmpty());
        const Result changed = run(R"({"list":[{"id":1,"v":"a"},{"id":2,"v":"b"}]})",
                                   R"({"list":[{"id":2,"v":"c"},{"id":1,"v":"a"}]})", rules);
        QCOMPARE(changed.diffs, QStringList{"Values are different: list[1].v; json1: b; json2: c"});
        const Result missing = run(R"({"list":[{"id":1},{"id":2}]})", R"({"list":[{"id":3},{"id":1}]})", rules);
        QCOMPARE(missing.diffs, (QStringList{"No such element in json2: list[1] (id: 2)",
                                             "No such element in json1: list[0] (id: 3)"}));
        // without matchBy the same arrays differ by position
        QVERIFY(run(R"({"list":[{"id":1},{"id":2}]})", R"({"list":[{"id":2},{"id":1}]})").different);
        // a rule on the elements still counts
        QVERIFY(run(R"({"list":[{"id":1},{"id":2}]})", R"({"list":[{"id":1}]})",
                    R"json({"t":{"list":{"matchBy":"id"},"list[x]":{"ignoreExistence":true}}})json").diffs.isEmpty());
    }

    void arraySizes()
    {
        QCOMPARE(run(R"({"l":[1,2,3]})", R"({"l":[1]})").diffs,
                 QStringList{"Array size is different: l; json1: 3; json2: 1"});
        QVERIFY(run(R"({"l":[1,2,3]})", R"({"l":[1]})", R"json({"t":{"l":{"ignoreArrObjSize":true}}})json").diffs.isEmpty());
    }

    void ignoredLinesCarryDescriptions()
    {
        const Result r = run(R"({"ts":1})", R"({"ts":2})",
                             R"json({"t":{"ts":{"ignoreValue":true,"description":"set per push"}}})json");
        QCOMPARE(r.ignored,
                 QStringList{"Ignored (ignoreValue): Values are different: ts; json1: 1; json2: 2 [set per push]"});
    }

    void numbersAreShownInFull()
    {
        QCOMPARE(run(R"({"ts":1733580000001,"p":2.75,"n":-3})", R"({"ts":1733580009991,"p":2.8,"n":-4})").diffs,
                 (QStringList{"Values are different: n; json1: -3; json2: -4",
                              "Values are different: p; json1: 2.75; json2: 2.8",
                              "Values are different: ts; json1: 1733580000001; json2: 1733580009991"}));
    }

    void wrongJson()
    {
        const Result r = run("{", "{}");
        QVERIFY(r.different);
        QVERIFY(r.diffs.first().startsWith("Wrong json..."));
        QCOMPARE(r.paths, QStringList{QString()});
    }

    void gatewayRulesInVersion2()
    {
        QString error;
        int version = 0;
        const QJsonObject rules = JsonRuleCompare::loadRulesFile(SRCDIR "data/gateway-rules-v2.json", &error, &version);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(version, 2);
        const QString push1 = R"([{"channel":"/push/event/v1/SBTE_1/en-gb","data":{"cometdCreateTimestamp":1,"hazelcastCreateTimestamp":2,"hazelcastReceiveTimestamp":null,"operation":"Update","type":"event","data":{"events":[{"id":"SBTE_1","name":"A"}]}}}])";
        const QString push2 = R"([{"channel":"/push/event/v1/SBTE_1/en-gb","data":{"cometdCreateTimestamp":7,"hazelcastCreateTimestamp":8,"hazelcastReceiveTimestamp":9,"operation":"Update","type":"event","data":{"events":[{"id":"SBTE_1","name":"B"}]}}}])";
        JsonRuleCompare c;
        c.setrulesVersion(version);
        c.setjsonCompareRulesObj(rules);
        c.setenableSwapCompare(true);
        c.setjsontemplate1(push1);
        c.setjsontemplate2(push2);
        c.setfilterRule(JsonRuleCompare::detectRuleSet(rules, push1));
        c.start();
        QCOMPARE(c.getdifflist(), QStringList{"Values are different: [0].data.data.events[0].name; json1: A; json2: B"});
        QCOMPARE(c.getignoredlist().size(), 3);
    }

    void versionInTheFile()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto write = [&dir](const QString &name, const QByteArray &text) {
            QFile f(dir.filePath(name));
            if (f.open(QIODevice::WriteOnly))
                f.write(text);
            return f.fileName();
        };
        QString error;
        int version = 0;
        JsonRuleCompare::loadRulesFile(write("v1.json", R"({"rules":{}})"), &error, &version);
        QCOMPARE(version, 1);
        JsonRuleCompare::loadRulesFile(write("v2.json", R"({"version":2,"rules":{}})"), &error, &version);
        QCOMPARE(version, 2);
        QVERIFY(JsonRuleCompare::loadRulesFile(write("v3.json", R"({"version":3,"rules":{"a":{}}})"), &error, &version).isEmpty());
        QVERIFY2(error.contains("newer"), qPrintable(error));
        QCOMPARE(version, 1);
    }

    void version1PathsFromItsLines()
    {
        QCOMPARE(JsonRuleCompare::pathOfDifference(
                     "#ErrorKey# Values are different: a(Object).c(Double); json1: 1; json2: 2"),
                 QStringLiteral("a(Object).c(Double)"));
        QCOMPARE(JsonRuleCompare::pathOfDifference("$ErrorKey$ No such key in json1 response: b(Double)"),
                 QStringLiteral("b(Double)"));
        QCOMPARE(JsonRuleCompare::pathOfDifference(
                     "#ErrorKey# Object size is different: (root); json1: 2; json2: 3"), QString());
        QCOMPARE(JsonRuleCompare::pathOfDifference("Wrong json... json1: x"), QString());

        JsonRuleCompare c;
        c.setenableSwapCompare(true);
        c.setjsontemplate1(R"({"l":[{"v":1}]})");
        c.setjsontemplate2(R"({"l":[{"v":2}]})");
        c.start();
        QCOMPARE(c.getdiffpaths(), (QStringList{"l(Array).[0](Object).v(Double)", "l(Array).[0](Object).v(Double)"}));
        QVERIFY(c.getignoredlist().isEmpty());
    }

    void pathHelpers()
    {
        QCOMPARE(JsonRuleCompare::anyIndexPath("[0].data.l[12].v"), QStringLiteral("[x].data.l[x].v"));
        QCOMPARE(JsonRuleCompare::anyIndexPath("[0](Object).l(Array).[3](Double)"),
                 QStringLiteral("[x](Object).l(Array).[x](Double)"));
        QCOMPARE(JsonRuleCompare::escapeKey("a.b[c]*\\d"), QStringLiteral("a\\.b\\[c]\\*\\\\d"));
    }
};

QTEST_GUILESS_MAIN(TestRulesV2)
#include "test_rulesv2.moc"
