#include "jsonrulecompare.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QStandardPaths>

JsonRuleCompare::JsonRuleCompare(QObject *parent) : QObject(parent)
{
}

JsonRuleCompare::~JsonRuleCompare()
{
}

void JsonRuleCompare::start()
{
    result = false;
    if (jsontemplate1.isNull() || jsontemplate2.isNull())
        return;
    if (rulesVersion >= 2)
    {
        startV2();
        return;
    }
    compareit(jsontemplate1, jsontemplate2, filterRule, false, difflist, result);
    if (enableSwapCompare)
        compareit(jsontemplate2, jsontemplate1, filterRule, true, difflist, result);
    diffpaths.clear();
    for (const QString &line : std::as_const(difflist))
        diffpaths << pathOfDifference(line);
}

QString JsonRuleCompare::pathOfDifference(const QString &line)
{
    // "<mark> <what>: <path>[; json1: ...]"
    if (!line.startsWith(QLatin1String("#ErrorKey# ")) && !line.startsWith(QLatin1String("$ErrorKey$ ")))
        return QString();
    const int colon = line.indexOf(QLatin1String(": "));
    if (colon < 0)
        return QString();
    QString path = line.mid(colon + 2);
    const int detail = path.indexOf(QLatin1String("; json"));
    if (detail >= 0)
        path.truncate(detail);
    if (line.contains(QLatin1String(" Undefined something goes wrong. ")))
        path = line.section(QLatin1String("goes wrong. "), 1);
    return path == QLatin1String("(root)") ? QString() : path;
}

QString JsonRuleCompare::anyIndexPath(const QString &path)
{
    static const QRegularExpression index(QStringLiteral("\\[[0-9]+\\]"));
    QString any = path;
    any.replace(index, QStringLiteral("[x]"));
    return any;
}

QString JsonRuleCompare::escapeKey(const QString &key)
{
    QString escaped;
    escaped.reserve(key.size());
    for (const QChar c : key)
    {
        if (c == QLatin1Char('.') || c == QLatin1Char('[') || c == QLatin1Char('*') || c == QLatin1Char('\\'))
            escaped += QLatin1Char('\\');
        escaped += c;
    }
    return escaped;
}

QString JsonRuleCompare::typeName(int mType)
{
    switch (mType) {
    case QJsonValue::Array:     return QStringLiteral("Array");
    case QJsonValue::String:    return QStringLiteral("String");
    case QJsonValue::Bool:      return QStringLiteral("Bool");
    case QJsonValue::Double:    return QStringLiteral("Double");
    case QJsonValue::Null:      return QStringLiteral("Null");
    case QJsonValue::Object:    return QStringLiteral("Object");
    case QJsonValue::Undefined: return QStringLiteral("Undefined");
    }
    qDebug() << "Fatal error wrong json type";
    return QStringLiteral("Fatal");
}

QString JsonRuleCompare::detectRuleSet(const QJsonObject &rules, const QString &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    const QJsonArray frame = doc.array();
    const QJsonObject message = frame.isEmpty() ? doc.object() : frame.at(0).toObject();
    const QString type = message.value(QStringLiteral("data")).toObject().value(QStringLiteral("type")).toString();
    if (!type.isEmpty() && rules.value(type).isObject())
        return type;
    if (rules.value(QStringLiteral("default")).isObject())
        return QStringLiteral("default");
    return QString();
}

QStringList JsonRuleCompare::defaultRuleLocations(const QString &configFolder)
{
    const QString fileName = QStringLiteral("comparerules.json");
    QStringList candidates;
    const QStringList configDirs = QStandardPaths::standardLocations(QStandardPaths::ConfigLocation);
    if (!configDirs.isEmpty())
        candidates << configDirs.first() + QLatin1Char('/') + configFolder + QLatin1Char('/') + fileName;
    candidates << QCoreApplication::applicationDirPath() + QLatin1Char('/') + fileName
               << QStringLiteral(":/") + fileName;
    return candidates;
}

QJsonObject JsonRuleCompare::loadRulesFile(const QString &path, QString *error, int *version)
{
    QString problem;
    QJsonObject rules;
    int fileVersion = 1;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        problem = QStringLiteral("%1: %2").arg(path, file.errorString());
    } else {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        const QJsonValue value = doc.object().value(QStringLiteral("rules"));
        if (parseError.error != QJsonParseError::NoError)
            problem = QStringLiteral("%1: %2 at offset %3")
                          .arg(path, parseError.errorString()).arg(parseError.offset);
        else if (!value.isObject())
            problem = QStringLiteral("%1: no \"rules\" object").arg(path);
        else
        {
            fileVersion = doc.object().value(QStringLiteral("version")).toInt(1);
            if (fileVersion > newestRulesVersion())
                problem = QStringLiteral("%1: rules version %2 is newer than this program reads (%3)")
                              .arg(path).arg(fileVersion).arg(newestRulesVersion());
            else
                rules = value.toObject();
        }
    }
    if (error)
        *error = problem;
    if (version)
        *version = problem.isEmpty() ? fileVersion : 1;
    return rules;
}

QJsonObject JsonRuleCompare::loadRules(const QStringList &candidates, QString *usedPath, QString *error, int *version)
{
    QStringList problems;
    for (const QString &path : candidates) {
        if (!QFile::exists(path))
            continue;
        QString problem;
        const QJsonObject rules = loadRulesFile(path, &problem, version);
        if (!problem.isEmpty()) {
            problems << problem;
            continue;
        }
        if (usedPath)
            *usedPath = path;
        if (error)
            *error = problems.join(QStringLiteral("; "));
        return rules;
    }
    if (usedPath)
        usedPath->clear();
    if (version)
        *version = 1;
    if (error)
        *error = problems.isEmpty() ? QStringLiteral("no comparerules.json found")
                                    : problems.join(QStringLiteral("; "));
    return QJsonObject();
}

JsonRuleCompare::Rule JsonRuleCompare::ruleFor(const QJsonObject &ruleSet, const QString &path)
{
    Rule rule;
    if (ruleSet.isEmpty())
        return rule;
    QJsonValue entry = ruleSet.value(path);
    if (!entry.isObject()) {
        static const QRegularExpression index(QStringLiteral("\\[[0-9]+\\]"));
        QString anyIndex = path;
        anyIndex.replace(index, QStringLiteral("[x]"));
        entry = ruleSet.value(anyIndex);
    }
    if (!entry.isObject())
        return rule;
    const QJsonObject flags = entry.toObject();
    rule.skip = flags.value(QStringLiteral("skip")).toBool();
    rule.ignoreExistence = flags.value(QStringLiteral("ignoreExistence")).toBool();
    rule.ignoreValue = flags.value(QStringLiteral("ignoreValue")).toBool();
    rule.ignoreArrObjSize = flags.value(QStringLiteral("ignoreArrObjSize")).toBool();
    rule.canBeNull = flags.value(QStringLiteral("canBeNull")).toBool();
    rule.canBeString = flags.value(QStringLiteral("canBeString")).toBool();
    rule.canBeNumber = flags.value(QStringLiteral("canBeNumber")).toBool();
    rule.canBeBool = flags.value(QStringLiteral("canBeBool")).toBool();
    return rule;
}

bool JsonRuleCompare::typeAllowed(const Rule &rule, const QJsonValue &other)
{
    return (rule.canBeNull && other.isNull())
        || (rule.canBeString && other.isString())
        || (rule.canBeNumber && other.isDouble())
        || (rule.canBeBool && other.isBool());
}

static QString scalarText(const QJsonValue &value)
{
    if (value.isBool())
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (value.isDouble())
        return QString::number(value.toDouble(), 'g', 10);
    return value.toString();
}

void JsonRuleCompare::compareValue(const QJsonValue &value1, const QJsonValue &value2, bool exists2,
                           const QString &path, const QJsonObject &ruleSet, bool swapcomparison,
                           QStringList &descr, bool &result) const
{
    const Rule rule = ruleFor(ruleSet, path);
    if (rule.skip)
        return;

    const QString prefix = swapcomparison ? QStringLiteral("$ErrorKey$") : QStringLiteral("#ErrorKey#");
    const QString name1 = swapcomparison ? QStringLiteral("json2") : QStringLiteral("json1");
    const QString name2 = swapcomparison ? QStringLiteral("json1") : QStringLiteral("json2");
    const QString shown = path.isEmpty() ? QStringLiteral("(root)") : path;
    const QString childBase = path.isEmpty() ? QString() : path + QLatin1Char('.');

    if (!exists2) {
        if (!rule.ignoreExistence) {
            descr.append(prefix + " No such key in " + name2 + " response: " + shown);
            result = true;
        }
        return;
    }
    if (value1.isUndefined()) {
        descr.append(prefix + " Undefined something goes wrong. " + shown);
        result = true;
        return;
    }
    if (value1.type() != value2.type()) {
        if (!typeAllowed(rule, value2)) {
            descr.append(prefix + " Types are different: " + shown + "; " + name1 + ": " + typeName(value1.type())
                         + "; " + name2 + ": " + typeName(value2.type()));
            result = true;
        }
        return;
    }

    switch (value1.type()) {
    case QJsonValue::Array: {
        const QJsonArray array1 = value1.toArray();
        const QJsonArray array2 = value2.toArray();
        if (array1.size() != array2.size() && !rule.ignoreArrObjSize) {
            descr.append(prefix + " Array size is different: " + shown + "; " + name1 + ": " + QString::number(array1.size())
                         + "; " + name2 + ": " + QString::number(array2.size()));
            result = true;
        }
        // elements past the end of the shorter array are covered by the size check
        const qsizetype common = qMin(array1.size(), array2.size());
        for (qsizetype i = 0; i < common; ++i) {
            const QJsonValue element = array1.at(i);
            const QString childPath = childBase + "[" + QString::number(i) + "](" + typeName(element.type()) + ")";
            compareValue(element, array2.at(i), true, childPath, ruleSet, swapcomparison, descr, result);
        }
        break;
    }
    case QJsonValue::Object: {
        const QJsonObject object1 = value1.toObject();
        const QJsonObject object2 = value2.toObject();
        if (object1.size() != object2.size() && !rule.ignoreArrObjSize) {
            descr.append(prefix + " Object size is different: " + shown + "; " + name1 + ": " + QString::number(object1.size())
                         + "; " + name2 + ": " + QString::number(object2.size()));
            result = true;
        }
        for (auto it = object1.constBegin(); it != object1.constEnd(); ++it) {
            const QString childPath = childBase + it.key() + "(" + typeName(it.value().type()) + ")";
            const auto other = object2.constFind(it.key());
            const bool present = other != object2.constEnd();
            compareValue(it.value(), present ? other.value() : QJsonValue(), present,
                         childPath, ruleSet, swapcomparison, descr, result);
        }
        break;
    }
    case QJsonValue::String:
    case QJsonValue::Bool:
    case QJsonValue::Double:
        if (value1 != value2 && !rule.ignoreValue) {
            descr.append(prefix + " Values are different: " + shown + "; " + name1 + ": " + scalarText(value1)
                         + "; " + name2 + ": " + scalarText(value2));
            result = true;
        }
        break;
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        break;
    }
}

/* Compares json1 (object or array root) against json2.
 * type: rule set name in jsonCompareRulesObj, "" for none.
 * swapcomparison: json1 is really the second document (labels and marks swap).
 */
bool JsonRuleCompare::compareit(const QString &json1, const QString &json2, const QString &type, bool swapcomparison, QStringList &descr, bool &result) const
{
    const QJsonObject ruleSet = jsonCompareRulesObj.value(type).toObject();
    if (ruleSet.isEmpty())
        qDebug() << "No rules applied, for" << type;
    else
        qDebug() << "Rule applied:" << type;

    QJsonParseError parseErrorJson1;
    QJsonParseError parseErrorJson2;
    const QJsonDocument json1Document = QJsonDocument::fromJson(json1.toUtf8(), &parseErrorJson1);
    const QJsonDocument json2Document = QJsonDocument::fromJson(json2.toUtf8(), &parseErrorJson2);
    if (parseErrorJson1.error != QJsonParseError::NoError || parseErrorJson2.error != QJsonParseError::NoError) {
        descr.append("Wrong json... json1: " + parseErrorJson1.errorString() + " json2: " + parseErrorJson2.errorString());
        result = true;
        return true;
    }
    const QJsonValue root1 = json1Document.isArray() ? QJsonValue(json1Document.array()) : QJsonValue(json1Document.object());
    const QJsonValue root2 = json2Document.isArray() ? QJsonValue(json2Document.array()) : QJsonValue(json2Document.object());
    compareValue(root1, root2, true, QString(), ruleSet, swapcomparison, descr, result);
    return result;
}
