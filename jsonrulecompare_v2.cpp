// Rules version 2 of JsonRuleCompare (see jsonrulecompare.h). Kept apart
// from the version 1 code so that one stays exactly as it was.
#include "jsonrulecompare.h"

#include <QJsonArray>
#include <QLocale>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QVector>

#include <cmath>

namespace
{
struct Flags
{
    bool skip = false;
    bool ignoreExistence = false;
    bool ignoreValue = false;
    bool ignoreArrObjSize = false;
    bool canBeNull = false;
    bool canBeString = false;
    bool canBeNumber = false;
    bool canBeBool = false;
    QString matchBy;            // own rule only, not passed to children
    QStringList descriptions;

    void add(const Flags &other)
    {
        skip |= other.skip;
        ignoreExistence |= other.ignoreExistence;
        ignoreValue |= other.ignoreValue;
        ignoreArrObjSize |= other.ignoreArrObjSize;
        canBeNull |= other.canBeNull;
        canBeString |= other.canBeString;
        canBeNumber |= other.canBeNumber;
        canBeBool |= other.canBeBool;
        for (const QString &d : other.descriptions)
            if (!descriptions.contains(d))
                descriptions << d;
    }

    Flags inherited() const
    {
        Flags child = *this;
        child.matchBy.clear();
        return child;
    }
};

struct Pattern
{
    QStringList segments;
    Flags flags;
};

// "a.b[2]\\.c" -> {"a", "b", "[2]", "\\.c"}; segments stay escaped, so
// they compare as text with the escaped steps of a document path.
QStringList splitPath(const QString &path)
{
    QStringList segments;
    QString current;
    for (int i = 0; i < path.size(); ++i)
    {
        const QChar c = path.at(i);
        if (c == QLatin1Char('\\') && i + 1 < path.size())
        {
            current += c;
            current += path.at(++i);
        }
        else if (c == QLatin1Char('.'))
        {
            if (!current.isEmpty())
                segments << current;
            current.clear();
        }
        else if (c == QLatin1Char('['))
        {
            if (!current.isEmpty())
                segments << current;
            const int end = path.indexOf(QLatin1Char(']'), i);
            if (end < 0)
            {
                current = path.mid(i);
                break;
            }
            segments << path.mid(i, end - i + 1);
            current.clear();
            i = end;
        }
        else
        {
            current += c;
        }
    }
    if (!current.isEmpty())
        segments << current;
    return segments;
}

bool isIndex(const QString &segment)
{
    return segment.startsWith(QLatin1Char('['));
}

bool matches(const QStringList &pattern, const QStringList &path)
{
    if (pattern.size() != path.size())
        return false;
    for (int i = 0; i < pattern.size(); ++i)
    {
        const QString &p = pattern.at(i);
        const QString &s = path.at(i);
        if (p == s)
            continue;
        if (p == QLatin1String("[x]") && isIndex(s))
            continue;
        if (p == QLatin1String("*") && !isIndex(s))
            continue;
        return false;
    }
    return true;
}

Flags flagsOf(const QJsonObject &entry)
{
    Flags f;
    f.skip = entry.value(QStringLiteral("skip")).toBool();
    f.ignoreExistence = entry.value(QStringLiteral("ignoreExistence")).toBool();
    f.ignoreValue = entry.value(QStringLiteral("ignoreValue")).toBool();
    f.ignoreArrObjSize = entry.value(QStringLiteral("ignoreArrObjSize")).toBool();
    f.canBeNull = entry.value(QStringLiteral("canBeNull")).toBool();
    f.canBeString = entry.value(QStringLiteral("canBeString")).toBool();
    f.canBeNumber = entry.value(QStringLiteral("canBeNumber")).toBool();
    f.canBeBool = entry.value(QStringLiteral("canBeBool")).toBool();
    f.matchBy = entry.value(QStringLiteral("matchBy")).toString();
    const QString description = entry.value(QStringLiteral("description")).toString();
    if (!description.isEmpty())
        f.descriptions << description;
    return f;
}

// The set's own rules and those of the sets it $extends (each set once).
void collectPatterns(const QJsonObject &rules, const QString &name, QSet<QString> &seen, QList<Pattern> &out)
{
    if (name.isEmpty() || seen.contains(name) || !rules.value(name).isObject())
        return;
    seen.insert(name);
    const QJsonObject set = rules.value(name).toObject();
    for (auto it = set.constBegin(); it != set.constEnd(); ++it)
    {
        if (it.key().startsWith(QLatin1Char('$')) || !it.value().isObject())
            continue;
        out << Pattern{splitPath(it.key()), flagsOf(it.value().toObject())};
    }
    const QJsonValue extends = set.value(QStringLiteral("$extends"));
    if (extends.isString())
        collectPatterns(rules, extends.toString(), seen, out);
    for (const QJsonValue &other : extends.toArray())
        collectPatterns(rules, other.toString(), seen, out);
}

QString scalarText(const QJsonValue &value)
{
    if (value.isBool())
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (value.isDouble())
    {
        // whole numbers (ids, millisecond timestamps) in full, others as short as is exact
        const double d = value.toDouble();
        if (d == std::floor(d) && std::fabs(d) < 9007199254740992.0)
            return QString::number(qint64(d));
        return QString::number(d, 'g', QLocale::FloatingPointShortest);
    }
    if (value.isNull())
        return QStringLiteral("null");
    return value.toString();
}

bool typeAllowed(const Flags &f, const QJsonValue &v)
{
    return (f.canBeNull && v.isNull()) || (f.canBeString && v.isString())
        || (f.canBeNumber && v.isDouble()) || (f.canBeBool && v.isBool());
}

QString joinPath(const QString &parent, const QString &step)
{
    if (parent.isEmpty() || isIndex(step))
        return parent + step;
    return parent + QLatin1Char('.') + step;
}

class Walker
{
public:
    QList<Pattern> patterns;
    bool bothWays = true;
    QStringList *diffs = nullptr;
    QStringList *paths = nullptr;
    QStringList *ignored = nullptr;
    bool *result = nullptr;

    Flags flagsAt(const QStringList &segments, const Flags &inherited) const
    {
        Flags f = inherited;
        for (const Pattern &p : patterns)
            if (matches(p.segments, segments))
            {
                f.add(p.flags);
                if (!p.flags.matchBy.isEmpty())
                    f.matchBy = p.flags.matchBy;
            }
        return f;
    }

    void walk(const QJsonValue &a, bool hasA, const QJsonValue &b, bool hasB,
              const QStringList &segments, const QString &path, const Flags &inherited)
    {
        const Flags f = flagsAt(segments, inherited);
        if (f.skip)
        {
            hide(f, path, QStringLiteral("skip"));
            return;
        }

        if (!hasA || !hasB)
        {
            if (!hasA && !bothWays)
                return;
            const QString text = QStringLiteral("No such key in %1: %2")
                                     .arg(hasA ? QStringLiteral("json2") : QStringLiteral("json1"), shown(path));
            if (f.ignoreExistence)
                hide(f, path, QStringLiteral("ignoreExistence"), text);
            else
                report(text, path);
            return;
        }

        if (a.type() != b.type())
        {
            const QString text = QStringLiteral("Types are different: %1; json1: %2; json2: %3")
                                     .arg(shown(path), JsonRuleCompare::typeName(a.type()),
                                          JsonRuleCompare::typeName(b.type()));
            if (typeAllowed(f, a) || typeAllowed(f, b))
                hide(f, path, QStringLiteral("canBe"), text);
            else
                report(text, path);
            return;
        }

        const Flags child = f.inherited();
        switch (a.type())
        {
        case QJsonValue::Object:
        {
            const QJsonObject oa = a.toObject();
            const QJsonObject ob = b.toObject();
            for (auto it = oa.constBegin(); it != oa.constEnd(); ++it)
            {
                const QString step = JsonRuleCompare::escapeKey(it.key());
                const auto other = ob.constFind(it.key());
                const bool present = other != ob.constEnd();
                walk(it.value(), true, present ? other.value() : QJsonValue(), present,
                     segments + QStringList{step}, joinPath(path, step), child);
            }
            for (auto it = ob.constBegin(); it != ob.constEnd(); ++it)
            {
                if (oa.contains(it.key()))
                    continue;
                const QString step = JsonRuleCompare::escapeKey(it.key());
                walk(QJsonValue(), false, it.value(), true, segments + QStringList{step},
                     joinPath(path, step), child);
            }
            break;
        }
        case QJsonValue::Array:
            if (f.matchBy.isEmpty())
                walkByPosition(a.toArray(), b.toArray(), segments, path, f, child);
            else
                walkByKey(a.toArray(), b.toArray(), segments, path, f, child);
            break;
        case QJsonValue::String:
        case QJsonValue::Bool:
        case QJsonValue::Double:
            if (a != b)
            {
                const QString text = QStringLiteral("Values are different: %1; json1: %2; json2: %3")
                                         .arg(shown(path), scalarText(a), scalarText(b));
                if (f.ignoreValue)
                    hide(f, path, QStringLiteral("ignoreValue"), text);
                else
                    report(text, path);
            }
            break;
        case QJsonValue::Null:
        case QJsonValue::Undefined:
            break;
        }
    }

private:
    static QString shown(const QString &path)
    {
        return path.isEmpty() ? QStringLiteral("(root)") : path;
    }

    void report(const QString &text, const QString &path)
    {
        *diffs << text;
        *paths << path;
        *result = true;
    }

    void hide(const Flags &f, const QString &path, const QString &flag, const QString &text = QString())
    {
        QString line = QStringLiteral("Ignored (%1): %2").arg(flag, text.isEmpty() ? shown(path) : text);
        if (!f.descriptions.isEmpty())
            line += QStringLiteral(" [") + f.descriptions.join(QStringLiteral("; ")) + QLatin1Char(']');
        *ignored << line;
    }

    void sizeCheck(int sizeA, int sizeB, const QString &path, const Flags &f)
    {
        if (sizeA == sizeB)
            return;
        const QString text = QStringLiteral("Array size is different: %1; json1: %2; json2: %3")
                                 .arg(shown(path)).arg(sizeA).arg(sizeB);
        if (f.ignoreArrObjSize)
            hide(f, path, QStringLiteral("ignoreArrObjSize"), text);
        else
            report(text, path);
    }

    void walkByPosition(const QJsonArray &a, const QJsonArray &b, const QStringList &segments,
                        const QString &path, const Flags &f, const Flags &child)
    {
        sizeCheck(int(a.size()), int(b.size()), path, f);
        const int common = int(qMin(a.size(), b.size()));
        for (int i = 0; i < common; ++i)
        {
            const QString step = QStringLiteral("[%1]").arg(i);
            walk(a.at(i), true, b.at(i), true, segments + QStringList{step}, path + step, child);
        }
    }

    void walkByKey(const QJsonArray &a, const QJsonArray &b, const QStringList &segments,
                   const QString &path, const Flags &f, const Flags &child)
    {
        const QString &key = f.matchBy;
        QVector<bool> usedB(int(b.size()), false);
        const auto keyOf = [&key](const QJsonValue &v, QJsonValue *out) {
            const QJsonObject o = v.toObject();
            if (!v.isObject() || !o.contains(key))
                return false;
            *out = o.value(key);
            return true;
        };
        const auto missing = [&](const QJsonValue &element, int index, bool inA) {
            QJsonValue id;
            keyOf(element, &id);
            const QString step = QStringLiteral("[%1]").arg(index);
            const Flags ef = flagsAt(segments + QStringList{step}, child);
            if (ef.skip)
            {
                hide(ef, path + step, QStringLiteral("skip"));
                return;
            }
            const QString text = QStringLiteral("No such element in %1: %2 (%3: %4)")
                                     .arg(inA ? QStringLiteral("json2") : QStringLiteral("json1"),
                                          path + step, key, scalarText(id));
            if (ef.ignoreExistence)
                hide(ef, path + step, QStringLiteral("ignoreExistence"), text);
            else
                report(text, path + step);
        };

        for (int i = 0; i < a.size(); ++i)
        {
            QJsonValue id;
            int match = -1;
            if (keyOf(a.at(i), &id))
            {
                for (int j = 0; j < b.size() && match < 0; ++j)
                {
                    QJsonValue other;
                    if (!usedB.at(j) && keyOf(b.at(j), &other) && other == id)
                        match = j;
                }
            }
            else if (i < b.size() && !usedB.at(i))
            {
                // no key: falls back to the same position
                QJsonValue other;
                if (!keyOf(b.at(i), &other))
                    match = i;
            }
            if (match < 0)
            {
                missing(a.at(i), i, true);
                continue;
            }
            usedB[match] = true;
            const QString step = QStringLiteral("[%1]").arg(i);
            walk(a.at(i), true, b.at(match), true, segments + QStringList{step}, path + step, child);
        }
        if (!bothWays)
            return;
        for (int j = 0; j < b.size(); ++j)
            if (!usedB.at(j))
                missing(b.at(j), j, false);
    }
};
}

void JsonRuleCompare::startV2()
{
    difflist.clear();
    diffpaths.clear();
    ignoredlist.clear();

    QJsonParseError error1;
    QJsonParseError error2;
    const QJsonDocument doc1 = QJsonDocument::fromJson(jsontemplate1.toUtf8(), &error1);
    const QJsonDocument doc2 = QJsonDocument::fromJson(jsontemplate2.toUtf8(), &error2);
    if (error1.error != QJsonParseError::NoError || error2.error != QJsonParseError::NoError)
    {
        difflist << "Wrong json... json1: " + error1.errorString() + " json2: " + error2.errorString();
        diffpaths << QString();
        result = true;
        return;
    }

    Walker walker;
    QSet<QString> seen;
    collectPatterns(jsonCompareRulesObj, filterRule, seen, walker.patterns);
    walker.bothWays = enableSwapCompare;
    walker.diffs = &difflist;
    walker.paths = &diffpaths;
    walker.ignored = &ignoredlist;
    walker.result = &result;
    const QJsonValue root1 = doc1.isArray() ? QJsonValue(doc1.array()) : QJsonValue(doc1.object());
    const QJsonValue root2 = doc2.isArray() ? QJsonValue(doc2.array()) : QJsonValue(doc2.object());
    walker.walk(root1, true, root2, true, QStringList(), QString(), Flags());
}
