#ifndef RULECOMPARECLI_H
#define RULECOMPARECLI_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

class QTextStream;

/*
 * Console compare: `qtjsondiff --compare [options] LEFT RIGHT`.
 * Runs on QCoreApplication (no display), prints the differences that
 * JsonRuleCompare finds and tells the result by exit code:
 *   0 all pairs equal, 1 differences found, 2 error (bad arguments,
 *   unreadable rules or files).
 * LEFT and RIGHT are two files, or two folders whose *.json files are
 * paired by their path inside the folder. --pairs FILE lists pairs
 * instead, one "left<TAB>right" per line.
 */
class RuleCompareCli
{
public:
    enum ExitCode
    {
        Equal = 0,
        Different = 1,
        Error = 2
    };

    // The switch that selects console mode; main() looks for it before
    // any QApplication exists.
    static bool wanted(int argc, char *argv[]);
    static bool wanted(const QStringList &arguments);

    // arguments: argv[0] first, as QCoreApplication::arguments().
    static int run(const QStringList &arguments, QTextStream &out, QTextStream &err);

    struct Pair
    {
        QString left;           // empty: the file is only on the right
        QString right;          // empty: the file is only on the left
        QString name;           // shown in the output
    };
    // *.json files of both folders paired by relative path, sorted.
    static QList<Pair> pairFolders(const QString &leftDir, const QString &rightDir);
    // "left<TAB>right" lines; blank lines and lines starting with # are
    // skipped. Relative paths are taken from the list file's folder.
    static QList<Pair> readPairList(const QString &path, QString *error);
};

#endif // RULECOMPARECLI_H
