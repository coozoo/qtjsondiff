#ifndef JSONRULECOMPARE_H
#define JSONRULECOMPARE_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonValue>

/*
 * Compares two JSON documents (object or array root) and lists the differences.
 *
 * Paths name every value from the root: an object key is "key(Type)", an array
 * element is "[i](Type)", joined with dots, for example
 *   [0](Object).data(Object).cometdCreateTimestamp(Double)
 * The same path is printed in each difference and is the key of a rule.
 *
 * Rules (comparerules.json, root object "rules"): rule sets by name, each maps
 * a path to flags. "[x]" in a rule path stands for any array index. Flags:
 *   skip              do not compare this value or anything inside it
 *   ignoreExistence   a missing key is not a difference
 *   ignoreValue       a different value is not a difference
 *   ignoreArrObjSize  a different array or object size is not a difference
 *   canBeNull / canBeString / canBeNumber / canBeBool
 *                     the other side may have this type instead
 *   description       free text, shown in the debug log only
 *
 * Rules version 2: a rules file with "version": 2 next to "rules".
 * Version 1 files keep the behaviour above, word for word.
 *   - Paths have no types: key names and [i] joined with dots, for example
 *     [0].data.cometdCreateTimestamp. In a rule, [x] is any index and * any
 *     key. A key holding '.', '[', '*' or '\' is written with a '\' before it.
 *   - One pass compares both documents: keys missing on either side are
 *     named once, nothing is reported twice. Object sizes are not reported
 *     (the missing keys are); array sizes are.
 *   - Every rule matching a path applies, and a rule on an object or array
 *     applies to everything inside it.
 *   - canBe* allow the type on either side: canBeNull lets null stand for a
 *     value in json1 or in json2.
 *   - matchBy "<key>" on an array pairs its objects by that key's value
 *     instead of by position.
 *   - "$extends": "name" (or a list) in a rule set takes the rules of other
 *     sets too, for example "default".
 *   - What the rules hid is listed (getignoredlist), with the description.
 */
class JsonRuleCompare : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString jsontemplate1
           READ getjsontemplate1
           WRITE setjsontemplate1
        )
    Q_PROPERTY(QString jsontemplate2
           READ getjsontemplate2
           WRITE setjsontemplate2
        )
    Q_PROPERTY(QStringList difflist
           READ getdifflist
           WRITE setdifflist
        )
    Q_PROPERTY(bool result
           READ getresult
           WRITE setresult
        )
    Q_PROPERTY(QString filterRule
           READ getfilterRule
           WRITE setfilterRule
        )
    Q_PROPERTY(QJsonObject jsonCompareRulesObj
           READ getjsonCompareRulesObj
           WRITE setjsonCompareRulesObj
        )
    Q_PROPERTY(bool enableSwapCompare
           READ getenableSwapCompare
           WRITE setenableSwapCompare
        )
public:
    explicit JsonRuleCompare(QObject *parent = nullptr);
    ~JsonRuleCompare();

    void setjsontemplate1(QString m_jsontemplate1)
    {
        jsontemplate1 = m_jsontemplate1;
    }
    QString getjsontemplate1() const
    { return jsontemplate1; }

    void setjsontemplate2(QString m_jsontemplate2)
    {
        jsontemplate2 = m_jsontemplate2;
    }
    QString getjsontemplate2() const
    { return jsontemplate2; }

    void setdifflist(QStringList m_difflist)
    {
        difflist = m_difflist;
    }
    QStringList getdifflist() const
    { return difflist; }

    void setresult(bool m_result)
    {
        result = m_result;
    }
    bool getresult() const
    { return result; }

    void setfilterRule(QString m_filterRule)
    {
        filterRule = m_filterRule;
    }
    QString getfilterRule() const
    { return filterRule; }

    void setjsonCompareRulesObj(QJsonObject m_jsonCompareRulesObj)
    {
        jsonCompareRulesObj = m_jsonCompareRulesObj;
    }
    QJsonObject getjsonCompareRulesObj() const
    { return jsonCompareRulesObj; }

    void setenableSwapCompare(bool m_enableSwapCompare)
    {
        enableSwapCompare = m_enableSwapCompare;
    }
    bool getenableSwapCompare() const
    { return enableSwapCompare; }

    // Compares json1 against json2 with the rule set `type` ("" = no rules);
    // appends differences to descr, sets result when there is one.
    bool compareit(const QString &json1, const QString &json2, const QString &type, bool swapcomparison, QStringList &descr, bool &result) const;
    void start();

    // Format of jsonCompareRulesObj: 1 (default) or 2, see above.
    void setrulesVersion(int version) { rulesVersion = version; }
    int getrulesVersion() const { return rulesVersion; }
    // The rule path of each difference in difflist, same order; empty for a
    // line without one (unreadable JSON).
    QStringList getdiffpaths() const { return diffpaths; }
    // Version 2: what the rules hid, one line each.
    QStringList getignoredlist() const { return ignoredlist; }

    static int newestRulesVersion() { return 2; }
    // The path in a version 1 difference line, empty when it has none.
    static QString pathOfDifference(const QString &line);
    // Every [n] of a path made [x] (any index).
    static QString anyIndexPath(const QString &path);
    // A key as a version 2 path step: '.', '[', '*' and '\' escaped.
    static QString escapeKey(const QString &key);

    static QString typeName(int mType);
    // Rule set for a message: the frame's data.type when the rules have it,
    // else "default" when they have that, else "" (no rules).
    static QString detectRuleSet(const QJsonObject &rules, const QString &json);
    // Where comparerules.json is looked for, in this order: the user's
    // config folder <ConfigLocation>/<configFolder>/, the program's folder,
    // then the copy built into the program (":/comparerules.json").
    static QStringList defaultRuleLocations(const QString &configFolder);
    // The "rules" object of one rules file; empty with error set when the
    // file can't be read, isn't JSON or has no "rules" object.
    // version: the file's "version", 1 when it has none. A version newer
    // than newestRulesVersion() is an error.
    static QJsonObject loadRulesFile(const QString &path, QString *error = nullptr, int *version = nullptr);
    // The "rules" object of the first readable file of candidates. usedPath
    // and error tell what was read and what went wrong on the way.
    static QJsonObject loadRules(const QStringList &candidates, QString *usedPath = nullptr,
                                 QString *error = nullptr, int *version = nullptr);

private:
    struct Rule
    {
        bool skip = false;
        bool ignoreExistence = false;
        bool ignoreValue = false;
        bool ignoreArrObjSize = false;
        bool canBeNull = false;
        bool canBeString = false;
        bool canBeNumber = false;
        bool canBeBool = false;
    };
    static Rule ruleFor(const QJsonObject &ruleSet, const QString &path);
    static bool typeAllowed(const Rule &rule, const QJsonValue &other);
    void compareValue(const QJsonValue &value1, const QJsonValue &value2, bool exists2,
                      const QString &path, const QJsonObject &ruleSet, bool swapcomparison,
                      QStringList &descr, bool &result) const;

    void startV2();

    QJsonObject jsonCompareRulesObj;
    int rulesVersion = 1;
    QStringList diffpaths;
    QStringList ignoredlist;
    QString jsontemplate1;
    QString jsontemplate2;
    QStringList difflist;
    bool result = false;
    QString filterRule;
    bool enableSwapCompare = false;
};

#endif // JSONRULECOMPARE_H
