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
    static QJsonObject loadRulesFile(const QString &path, QString *error = nullptr);
    // The "rules" object of the first readable file of candidates. usedPath
    // and error tell what was read and what went wrong on the way.
    static QJsonObject loadRules(const QStringList &candidates, QString *usedPath = nullptr,
                                 QString *error = nullptr);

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

    QJsonObject jsonCompareRulesObj;
    QString jsontemplate1;
    QString jsontemplate2;
    QStringList difflist;
    bool result = false;
    QString filterRule;
    bool enableSwapCompare = false;
};

#endif // JSONRULECOMPARE_H
