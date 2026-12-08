#include <QtTest>
#include <QTemporaryDir>

#include "commandlineparser.h"

/*
 * The command line modes the app has today. Error cases end the
 * process (QCommandLineParser::showHelp), so only the accepted forms
 * are checked in-process here.
 */
class TestCli : public QObject
{
    Q_OBJECT

private:
    static QStringList args(const QStringList &rest)
    {
        return QStringList{QStringLiteral("qtjsondiff")} + rest;
    }

private slots:
    void noFilesIsPlainGui()
    {
        CommandLineParser p;
        QCOMPARE(p.parse(args({})), Gui);
        QVERIFY(p.files().isEmpty());
    }

    void oneFileIsTree()
    {
        CommandLineParser p;
        QCOMPARE(p.parse(args({"a.json"})), Tree);
        QCOMPARE(p.files(), QStringList{"a.json"});
    }

    void twoFilesAreDiff()
    {
        CommandLineParser p;
        QCOMPARE(p.parse(args({"a.json", "https://example.org/b"})), Diff);
        QCOMPARE(p.files(), (QStringList{"a.json", "https://example.org/b"}));
    }

    void inlineConfigForTree()
    {
        CommandLineParser p;
        QCOMPARE(p.parse(args({"--config", "curl -X POST", "https://example.org/a"})), Tree);
        QCOMPARE(p.configCurl(), QStringLiteral("curl -X POST"));
        QVERIFY(p.leftConfigCurl().isEmpty());
        QVERIFY(p.rightConfigCurl().isEmpty());
        QVERIFY(!p.noHttpDefaults());
    }

    void configFilesForDiffSides()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString leftPath = dir.filePath("left.curl");
        QFile f(leftPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("curl -H 'X-Side: left'");
        f.close();

        CommandLineParser p;
        QCOMPARE(p.parse(args({"--config-left-file", leftPath,
                               "--config-right", "curl -X PUT",
                               "--no-http-defaults",
                               "a.json", "b.json"})), Diff);
        QCOMPARE(p.leftConfigCurl(), QStringLiteral("curl -H 'X-Side: left'"));
        QCOMPARE(p.rightConfigCurl(), QStringLiteral("curl -X PUT"));
        QVERIFY(p.configCurl().isEmpty());
        QVERIFY(p.noHttpDefaults());
    }
};

QTEST_MAIN(TestCli)
#include "test_cli.moc"
