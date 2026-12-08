#include <QtTest>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "jsonrulecompare.h"

// Rule entry with the given flags set to true.
static QJsonObject flags(const QStringList &names)
{
    QJsonObject rule;
    for (const QString &name : names)
        rule.insert(name, true);
    return rule;
}

class TestRuleCompare : public QObject
{
    Q_OBJECT

private:
    // json1 vs json2 with the rule set "t" built from path -> flags.
    QStringList diff(const QString &json1, const QString &json2, const QJsonObject &ruleSet = QJsonObject(),
                     bool *result = nullptr)
    {
        JsonRuleCompare c;
        QJsonObject rules;
        rules.insert(QStringLiteral("t"), ruleSet);
        c.setjsonCompareRulesObj(rules);
        QStringList descr;
        bool res = false;
        c.compareit(json1, json2, QStringLiteral("t"), false, descr, res);
        if (result)
            *result = res;
        return descr;
    }

private slots:
    void equalDocumentsHaveNoDifference()
    {
        bool result = true;
        const QStringList d = diff(R"({"a":1,"b":[1,{"c":"x"}]})", R"({"a":1,"b":[1,{"c":"x"}]})", {}, &result);
        QVERIFY(d.isEmpty());
        QVERIFY(!result);
    }

    void valueDifferenceShowsFullPath()
    {
        const QStringList d = diff(R"({"a":{"b":{"x":1},"c":{"y":1}}})", R"({"a":{"b":{"x":1},"c":{"y":2}}})");
        QCOMPARE(d, QStringList{"#ErrorKey# Values are different: a(Object).c(Object).y(Double); json1: 1; json2: 2"});
    }

    void siblingPathsDoNotAccumulate()
    {
        // the second nested sibling must not carry the first one's key in its path
        const QStringList d = diff(R"({"s":[[1],[2]],"o":{"p":{"v":1},"q":{"v":1}}})",
                                   R"({"s":[[1],[3]],"o":{"p":{"v":1},"q":{"v":2}}})");
        QVERIFY2(d.contains("#ErrorKey# Values are different: s(Array).[1](Array).[0](Double); json1: 2; json2: 3"), qPrintable(d.join('\n')));
        QVERIFY2(d.contains("#ErrorKey# Values are different: o(Object).q(Object).v(Double); json1: 1; json2: 2"), qPrintable(d.join('\n')));
        QCOMPARE(d.size(), 2);
    }

    void arrayRootIsCompared()
    {
        const QStringList d = diff(R"([{"channel":"/a","data":{"v":1}}])", R"([{"channel":"/a","data":{"v":2}}])");
        QCOMPARE(d, QStringList{"#ErrorKey# Values are different: [0](Object).data(Object).v(Double); json1: 1; json2: 2"});
    }

    void canBeNumberAllowsNumber()
    {
        QJsonObject rules;
        rules.insert("id(String)", flags({"canBeNumber"}));
        QVERIFY(diff(R"({"id":"5"})", R"({"id":5})", rules).isEmpty());
        // without the rule it is a type difference
        QCOMPARE(diff(R"({"id":"5"})", R"({"id":5})").size(), 1);
    }

    void canBeFlagsAllowOnlyTheirType()
    {
        QJsonObject rules;
        rules.insert("id(String)", flags({"canBeNull"}));
        QVERIFY(diff(R"({"id":"5"})", R"({"id":null})", rules).isEmpty());
        QCOMPARE(diff(R"({"id":"5"})", R"({"id":true})", rules),
                 QStringList{"#ErrorKey# Types are different: id(String); json1: String; json2: Bool"});
    }

    void anyIndexRuleMatchesEveryElement()
    {
        QJsonObject rules;
        rules.insert("list(Array).[x](Object).ts(Double)", flags({"ignoreValue"}));
        QVERIFY(diff(R"({"list":[{"ts":1},{"ts":2}]})", R"({"list":[{"ts":9},{"ts":8}]})", rules).isEmpty());
    }

    void exactIndexRuleMatchesOnlyThatElement()
    {
        QJsonObject rules;
        rules.insert("list(Array).[0](Double)", flags({"ignoreValue"}));
        QCOMPARE(diff(R"({"list":[1,2]})", R"({"list":[9,8]})", rules),
                 QStringList{"#ErrorKey# Values are different: list(Array).[1](Double); json1: 2; json2: 8"});
    }

    void skipSkipsTheWholeSubtree()
    {
        QJsonObject rules;
        rules.insert("meta(Object)", flags({"skip"}));
        QVERIFY(diff(R"({"meta":{"a":1,"b":[1]},"v":1})", R"({"meta":{"a":2,"c":3}, "v":1})", rules).isEmpty());
    }

    void ignoreExistenceAndSize()
    {
        QJsonObject rules;
        rules.insert("o(Object)", flags({"ignoreArrObjSize"}));
        rules.insert("o(Object).extra(Double)", flags({"ignoreExistence"}));
        QVERIFY(diff(R"({"o":{"a":1,"extra":2}})", R"({"o":{"a":1}})", rules).isEmpty());
        QCOMPARE(diff(R"({"o":{"a":1,"extra":2}})", R"({"o":{"a":1}})").size(), 2);
    }

    void ruleFlagsDoNotCarryOver()
    {
        // a rule on one key must not leak into the next key
        QJsonObject rules;
        rules.insert("a(Double)", flags({"ignoreValue"}));
        QCOMPARE(diff(R"({"a":1,"b":1})", R"({"a":2,"b":2})", rules),
                 QStringList{"#ErrorKey# Values are different: b(Double); json1: 1; json2: 2"});
    }

    void compareDoesNotChangeTheRules()
    {
        JsonRuleCompare c;
        QJsonObject rules;
        rules.insert("t", QJsonObject{{"a(Double)", flags({"ignoreValue"})}});
        c.setjsonCompareRulesObj(rules);
        QStringList descr;
        bool result = false;
        c.compareit(R"({"a":1,"b":{"c":1}})", R"({"a":2,"b":{"c":1}})", "missing", false, descr, result);
        c.compareit(R"({"a":1,"b":{"c":1}})", R"({"a":2,"b":{"c":1}})", "t", false, descr, result);
        QCOMPARE(c.getjsonCompareRulesObj(), rules);
    }

    void swapCompareFindsKeysMissingInJson1()
    {
        JsonRuleCompare c;
        c.setenableSwapCompare(true);
        c.setjsontemplate1(R"({"a":1})");
        c.setjsontemplate2(R"({"a":1,"b":2})");
        c.setfilterRule(QString());
        c.start();
        QVERIFY(c.getresult());
        QVERIFY2(c.getdifflist().contains("$ErrorKey$ No such key in json1 response: b(Double)"), qPrintable(c.getdifflist().join('\n')));
    }

    void wrongJsonIsReported()
    {
        bool result = false;
        const QStringList d = diff("{", "{}", {}, &result);
        QVERIFY(result);
        QCOMPARE(d.size(), 1);
        QVERIFY(d.first().startsWith("Wrong json..."));
    }

    void detectRuleSetUsesMessageType()
    {
        QJsonObject rules;
        rules.insert("selection", QJsonObject{{"x(Double)", flags({"skip"})}});
        rules.insert("default", QJsonObject{{"y(Double)", flags({"skip"})}});
        const QString selection = R"([{"channel":"/c","data":{"type":"selection","operation":"Update"}}])";
        const QString market = R"([{"channel":"/c","data":{"type":"market","operation":"Update"}}])";
        QCOMPARE(JsonRuleCompare::detectRuleSet(rules, selection), QString("selection"));
        QCOMPARE(JsonRuleCompare::detectRuleSet(rules, market), QString("default"));
        rules.remove("default");
        QCOMPARE(JsonRuleCompare::detectRuleSet(rules, market), QString());
        QCOMPARE(JsonRuleCompare::detectRuleSet(rules, "not json"), QString());
    }

    void shippedDefaultRulesIgnoreTimestamps()
    {
        QFile file(QStringLiteral(SRCDIR "data/gateway-rules.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject rules = QJsonDocument::fromJson(file.readAll()).object().value("rules").toObject();
        QVERIFY(rules.value("default").isObject());

        const QString push1 = R"([{"channel":"/push/event/v1/SBTE_1/en-gb","data":{"cometdCreateTimestamp":1,"hazelcastCreateTimestamp":2,"hazelcastReceiveTimestamp":3,"operation":"Update","type":"event","data":{"events":[{"id":"SBTE_1","name":"A"}]}}}])";
        const QString push2 = R"([{"channel":"/push/event/v1/SBTE_1/en-gb","data":{"cometdCreateTimestamp":7,"hazelcastCreateTimestamp":8,"hazelcastReceiveTimestamp":9,"operation":"Update","type":"event","data":{"events":[{"id":"SBTE_1","name":"B"}]}}}])";
        JsonRuleCompare c;
        c.setjsonCompareRulesObj(rules);
        QStringList descr;
        bool result = false;
        c.compareit(push1, push2, JsonRuleCompare::detectRuleSet(rules, push1), false, descr, result);
        QCOMPARE(descr, QStringList{"#ErrorKey# Values are different: [0](Object).data(Object).data(Object).events(Array).[0](Object).name(String); json1: A; json2: B"});
    }
    void loadRulesFileReadsTheRulesObject()
    {
        QString error;
        const QJsonObject rules = JsonRuleCompare::loadRulesFile(QStringLiteral(SRCDIR "data/gateway-rules.json"), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(rules.value("default").isObject());
    }

    void loadRulesFileTellsWhatIsWrong()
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
        QVERIFY(JsonRuleCompare::loadRulesFile(dir.filePath("missing.json"), &error).isEmpty());
        QVERIFY(error.contains("missing.json"));
        QVERIFY(JsonRuleCompare::loadRulesFile(write("bad.json", "{"), &error).isEmpty());
        QVERIFY2(error.contains("offset"), qPrintable(error));
        QVERIFY(JsonRuleCompare::loadRulesFile(write("norules.json", "{\"x\":{}}"), &error).isEmpty());
        QVERIFY2(error.contains("no \"rules\" object"), qPrintable(error));
    }

    void loadRulesTakesTheFirstGoodCandidate()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile bad(dir.filePath("bad.json"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("{");
        bad.close();
        const QString good = QStringLiteral(SRCDIR "data/gateway-rules.json");

        QString used;
        QString error;
        const QJsonObject rules = JsonRuleCompare::loadRules(
            {dir.filePath("absent.json"), bad.fileName(), good}, &used, &error);
        QCOMPARE(used, good);
        QVERIFY(rules.value("default").isObject());
        QVERIFY2(error.contains("bad.json"), qPrintable(error));

        QVERIFY(JsonRuleCompare::loadRules({dir.filePath("absent.json")}, &used, &error).isEmpty());
        QVERIFY(used.isEmpty());
        QCOMPARE(error, QStringLiteral("no comparerules.json found"));
    }

    void defaultLocationsUseTheGivenFolder()
    {
        const QStringList places = JsonRuleCompare::defaultRuleLocations("someapp");
        QCOMPARE(places.size(), 3);
        QVERIFY(places.at(0).endsWith("/someapp/comparerules.json"));
        QCOMPARE(places.at(2), QStringLiteral(":/comparerules.json"));
    }
};

QTEST_GUILESS_MAIN(TestRuleCompare)
#include "test_rulecompare.moc"
