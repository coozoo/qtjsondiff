#include "rulecomparecli.h"
#include "jsonrulecompare.h"

#include <QCommandLineParser>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QTextStream>

namespace
{
const char kSwitch[] = "--compare";

QString readFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        *error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return QString();
    }
    const QByteArray data = file.readAll();
    QJsonParseError parseError;
    QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        *error = QStringLiteral("%1: %2 at offset %3")
                     .arg(path, parseError.errorString()).arg(parseError.offset);
        return QString();
    }
    return QString::fromUtf8(data);
}

QStringList jsonFilesIn(const QString &dir)
{
    QStringList files;
    // absolute on both sides: relativeFilePath() of a relative path gives it back unchanged
    const QString absolute = QFileInfo(dir).absoluteFilePath();
    const QDir root(absolute);
    QDirIterator it(absolute, QStringList{QStringLiteral("*.json")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        files << root.relativeFilePath(it.next());
    return files;
}
}

bool RuleCompareCli::wanted(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], kSwitch) == 0)
            return true;
    return false;
}

bool RuleCompareCli::wanted(const QStringList &arguments)
{
    return arguments.mid(1).contains(QLatin1String(kSwitch));
}

QList<RuleCompareCli::Pair> RuleCompareCli::pairFolders(const QString &leftDir, const QString &rightDir)
{
    const QStringList leftFiles = jsonFilesIn(leftDir);
    const QStringList rightFiles = jsonFilesIn(rightDir);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QSet<QString> names(leftFiles.begin(), leftFiles.end());
    const QSet<QString> rightNames(rightFiles.begin(), rightFiles.end());
#else
    QSet<QString> names = leftFiles.toSet();
    const QSet<QString> rightNames = rightFiles.toSet();
#endif
    const QSet<QString> leftNames = names;
    names.unite(rightNames);
    QStringList sorted = names.values();
    sorted.sort();

    QList<Pair> pairs;
    for (const QString &name : std::as_const(sorted))
    {
        Pair pair;
        pair.name = name;
        if (leftNames.contains(name))
            pair.left = QDir(leftDir).filePath(name);
        if (rightNames.contains(name))
            pair.right = QDir(rightDir).filePath(name);
        pairs << pair;
    }
    return pairs;
}

QList<RuleCompareCli::Pair> RuleCompareCli::readPairList(const QString &path, QString *error)
{
    QList<Pair> pairs;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        *error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return pairs;
    }
    const QDir base = QFileInfo(path).absoluteDir();
    int lineNumber = 0;
    while (!file.atEnd())
    {
        ++lineNumber;
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QStringList parts = line.split(QLatin1Char('\t'));
        if (parts.size() != 2 || parts.at(0).trimmed().isEmpty() || parts.at(1).trimmed().isEmpty())
        {
            *error = QStringLiteral("%1:%2: expected \"left<TAB>right\"").arg(path).arg(lineNumber);
            return QList<Pair>();
        }
        Pair pair;
        pair.left = base.filePath(parts.at(0).trimmed());
        pair.right = base.filePath(parts.at(1).trimmed());
        pair.name = parts.at(0).trimmed() + QStringLiteral(" <-> ") + parts.at(1).trimmed();
        pairs << pair;
    }
    error->clear();
    return pairs;
}

int RuleCompareCli::run(const QStringList &arguments, QTextStream &out, QTextStream &err)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Console compare of JSON files with rules.\n"
        "Exit code: 0 equal, 1 differences, 2 error."));
    const QCommandLineOption helpOption(QStringList{"h", "help"}, QStringLiteral("Show this help."));
    const QCommandLineOption compareOption(QStringLiteral("compare"),
        QStringLiteral("Console compare mode (this mode)."));
    const QCommandLineOption rulesOption(QStringLiteral("rules"),
        QStringLiteral("Rules file (comparerules.json format)."), QStringLiteral("file"));
    const QCommandLineOption ruleSetOption(QStringLiteral("rule-set"),
        QStringLiteral("Rule set to use. Default: the message's data.type when the rules "
                       "have it, else \"default\", else none."), QStringLiteral("name"));
    const QCommandLineOption pairsOption(QStringLiteral("pairs"),
        QStringLiteral("File with one \"left<TAB>right\" pair per line, instead of LEFT RIGHT."),
        QStringLiteral("file"));
    const QCommandLineOption formatOption(QStringLiteral("format"),
        QStringLiteral("Output: text (default) or json."), QStringLiteral("format"), QStringLiteral("text"));
    const QCommandLineOption oneWayOption(QStringLiteral("one-way"),
        QStringLiteral("Only look for left's keys in right (keys missing in left are not reported)."));
    const QCommandLineOption quietOption(QStringList{"q", "quiet"},
        QStringLiteral("Print nothing, tell the result by exit code only."));
    const QCommandLineOption ignoredOption(QStringLiteral("show-ignored"),
        QStringLiteral("Also list what the rules hid (rules version 2)."));
    parser.addOptions({helpOption, compareOption, rulesOption, ruleSetOption, pairsOption,
                       formatOption, oneWayOption, quietOption, ignoredOption});
    parser.addPositionalArgument(QStringLiteral("left"), QStringLiteral("File or folder."), QStringLiteral("LEFT"));
    parser.addPositionalArgument(QStringLiteral("right"), QStringLiteral("File or folder."), QStringLiteral("RIGHT"));

    if (!parser.parse(arguments))
    {
        err << parser.errorText() << "\n";
        return Error;
    }
    if (parser.isSet(helpOption))
    {
        out << parser.helpText();
        return Equal;
    }
    const QString format = parser.value(formatOption);
    if (format != QLatin1String("text") && format != QLatin1String("json"))
    {
        err << "--format must be text or json\n";
        return Error;
    }

    QJsonObject rules;
    int rulesVersion = 1;
    if (parser.isSet(rulesOption))
    {
        QString error;
        rules = JsonRuleCompare::loadRulesFile(parser.value(rulesOption), &error, &rulesVersion);
        if (!error.isEmpty())
        {
            err << error << "\n";
            return Error;
        }
    }
    const QString fixedRuleSet = parser.value(ruleSetOption);
    if (!fixedRuleSet.isEmpty() && !rules.value(fixedRuleSet).isObject())
    {
        err << "rule set \"" << fixedRuleSet << "\" is not in the rules\n";
        return Error;
    }

    QList<Pair> pairs;
    const QStringList positional = parser.positionalArguments();
    if (parser.isSet(pairsOption))
    {
        if (!positional.isEmpty())
        {
            err << "--pairs takes no LEFT RIGHT\n";
            return Error;
        }
        QString error;
        pairs = readPairList(parser.value(pairsOption), &error);
        if (!error.isEmpty())
        {
            err << error << "\n";
            return Error;
        }
    }
    else
    {
        if (positional.size() != 2)
        {
            err << "give LEFT and RIGHT (two files or two folders), or --pairs FILE\n";
            return Error;
        }
        const QFileInfo left(positional.at(0));
        const QFileInfo right(positional.at(1));
        if (left.isDir() != right.isDir())
        {
            err << "LEFT and RIGHT must both be files or both be folders\n";
            return Error;
        }
        if (left.isDir())
            pairs = pairFolders(positional.at(0), positional.at(1));
        else
            pairs << Pair{positional.at(0), positional.at(1),
                          positional.at(0) + QStringLiteral(" <-> ") + positional.at(1)};
    }

    const bool quiet = parser.isSet(quietOption);
    const bool json = format == QLatin1String("json");
    int equal = 0, different = 0, missing = 0, errors = 0;
    QJsonArray jsonPairs;

    for (const Pair &pair : std::as_const(pairs))
    {
        QString status;
        QString ruleSet;
        QString problem;
        QStringList differences;
        QStringList ignored;
        if (pair.left.isEmpty() || pair.right.isEmpty())
        {
            status = pair.left.isEmpty() ? QStringLiteral("onlyRight") : QStringLiteral("onlyLeft");
            ++missing;
        }
        else
        {
            QString leftError, rightError;
            const QString leftJson = readFile(pair.left, &leftError);
            const QString rightJson = readFile(pair.right, &rightError);
            if (!leftError.isEmpty() || !rightError.isEmpty())
            {
                status = QStringLiteral("error");
                QStringList problems{leftError, rightError};
                problems.removeAll(QString());
                problem = problems.join(QStringLiteral("; "));
                ++errors;
            }
            else
            {
                JsonRuleCompare compare;
                compare.setjsonCompareRulesObj(rules);
                compare.setrulesVersion(rulesVersion);
                compare.setenableSwapCompare(!parser.isSet(oneWayOption));
                compare.setjsontemplate1(leftJson);
                compare.setjsontemplate2(rightJson);
                ruleSet = fixedRuleSet.isEmpty() ? JsonRuleCompare::detectRuleSet(rules, leftJson) : fixedRuleSet;
                compare.setfilterRule(ruleSet);
                compare.start();
                differences = compare.getdifflist();
                ignored = compare.getignoredlist();
                if (compare.getresult())
                {
                    status = QStringLiteral("different");
                    ++different;
                }
                else
                {
                    status = QStringLiteral("equal");
                    ++equal;
                }
            }
        }

        if (quiet)
            continue;
        if (json)
        {
            QJsonObject entry{{"name", pair.name}, {"left", pair.left}, {"right", pair.right},
                              {"status", status}, {"ruleSet", ruleSet}};
            if (!problem.isEmpty())
                entry.insert(QStringLiteral("error"), problem);
            entry.insert(QStringLiteral("differences"), QJsonArray::fromStringList(differences));
            if (parser.isSet(ignoredOption))
                entry.insert(QStringLiteral("ignored"), QJsonArray::fromStringList(ignored));
            jsonPairs.append(entry);
            continue;
        }
        if (status == QLatin1String("equal"))
            out << "EQUAL      " << pair.name << "\n";
        else if (status == QLatin1String("onlyLeft"))
            out << "ONLY LEFT  " << pair.name << "\n";
        else if (status == QLatin1String("onlyRight"))
            out << "ONLY RIGHT " << pair.name << "\n";
        else if (status == QLatin1String("error"))
            out << "ERROR      " << pair.name << ": " << problem << "\n";
        else
        {
            out << "DIFFERENT  " << pair.name
                << " (rule set: " << (ruleSet.isEmpty() ? QStringLiteral("none") : ruleSet) << ")\n";
            for (const QString &line : std::as_const(differences))
                out << "    " << line << "\n";
        }
        if (parser.isSet(ignoredOption))
            for (const QString &line : std::as_const(ignored))
                out << "    " << line << "\n";
    }

    if (!quiet)
    {
        if (json)
        {
            const QJsonObject summary{{"pairs", int(pairs.size())}, {"equal", equal}, {"different", different},
                                      {"missing", missing}, {"errors", errors}};
            out << QJsonDocument(QJsonObject{{"pairs", jsonPairs}, {"summary", summary}}).toJson();
        }
        else
        {
            out << "Pairs: " << pairs.size() << ", equal: " << equal << ", different: " << different
                << ", missing: " << missing << ", errors: " << errors << "\n";
        }
    }
    out.flush();

    if (errors > 0)
        return Error;
    return (different > 0 || missing > 0) ? Different : Equal;
}
