/* Author: Yuriy Kuzin
 */
#ifndef QJSONCOMPARELIST_H
#define QJSONCOMPARELIST_H

#include <QWidget>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

class QComboBox;
class QJsonDiff;
class QLabel;
class QLineEdit;
class QListView;
class QSplitter;
class QStandardItemModel;
class QTableView;
class QToolButton;
class QWidget;

/*
 * A log of compares: every addItem() compares two JSON texts with the
 * rules (JsonRuleCompare) and appends one row, green when equal, red
 * when not. Selecting a row lists its differences and, when the diff
 * view is on, shows the pair side by side.
 *
 * The rules bar (toggled by the "Rules" button, like the browse bar of
 * QJsonContainer) tells which rules apply and opens, reloads or resets
 * them. Changing the rules compares every row again.
 *
 * Rules can be made from the differences: right click a difference and
 * pick what the rule allows (its value, its absence, ...), for that
 * element or for any array index. "Edit..." shows the whole rules file
 * as JSON; "Save" writes it. What the rules hid is listed, greyed, under
 * the differences.
 *
 * Like QJsonContainer, the widget puts its layout on the parent:
 *   new QJsonCompareList(ui->comparelist_tab);
 */
class QJsonCompareList : public QWidget
{
    Q_OBJECT

public:
    explicit QJsonCompareList(QWidget *parent = nullptr);
    ~QJsonCompareList() override;

    // Compares json1 with json2 and appends a row. ruleSet: a rule set
    // name, or empty for the automatic choice (data.type when the rules
    // have it, else "default", else none). Returns true when they differ.
    bool addItem(const QString &description, const QString &ruleSet,
                 const QString &json1, const QString &json2);
    void clear();
    int count() const;

    // The selected row's texts; empty when nothing is selected.
    QString getJson1() const;
    QString getJson2() const;
    QStringList differences(int row) const;
    // Rule path of each difference of the row, same order.
    QStringList differencePaths(int row) const;
    // What the rules hid in the row (rules version 2).
    QStringList ignored(int row) const;
    bool isDifferent(int row) const;
    QString ruleSetUsed(int row) const;

    // Rules. sourcePath is only shown (and saved by hosts); setRules
    // with an empty object means "no rules". version: the rules format,
    // see JsonRuleCompare.
    void setRules(const QJsonObject &rules, const QString &sourcePath = QString(), int version = 1);
    QJsonObject rules() const { return mRules; }
    QString rulesPath() const { return mRulesPath; }
    int rulesVersion() const { return mRulesVersion; }
    // The format used while there are no rules, and so for rules made
    // from scratch here. 1 by default (as qtgwclient's list).
    void setNewRulesVersion(int version);
    int newRulesVersion() const { return mNewRulesVersion; }

    // Adds flag (ignoreValue, ignoreExistence, ignoreArrObjSize, skip,
    // canBeNull, canBeString, canBeNumber, canBeBool) to the rule for path
    // in ruleSet (empty: the chosen set, else "default"); makes the set
    // and the rule when missing. Compares every row again.
    bool addRule(const QString &path, const QString &flag, const QString &ruleSet = QString());
    // Rules changed here and not saved yet.
    bool isRulesModified() const { return mRulesModified; }
    // Writes the rules (with "version" when it is above 1); returns why not.
    QString saveRules(const QString &path);
    // Reads a rules file; on error keeps the current rules and returns why.
    QString loadRulesFile(const QString &path);
    // The first readable comparerules.json of
    // JsonRuleCompare::defaultRuleLocations(configFolder). Returns the
    // path read, empty when none.
    QString loadDefaultRules(const QString &configFolder);
    void resetRules();
    bool hasRules() const { return !mRules.isEmpty(); }

    // The rule set every row uses; empty = automatic per row.
    void setRuleSet(const QString &name);
    QString ruleSet() const { return mForcedRuleSet; }

    // Also look for keys json1 lacks (a second, swapped pass). On by default.
    void setSwapCompare(bool on);
    bool swapCompare() const { return mSwap; }

    // Oldest rows are dropped above this many; 0 = no limit (default).
    void setMaxRows(int rows);
    int maxRows() const { return mMaxRows; }

    // Rows with differences are appended to a log file in logDir
    // (default: <AppDataLocation>/logs). Off by default.
    void setLogEnabled(bool on);
    bool isLogEnabled() const { return mLogEnabled; }
    void setLogDir(const QString &dir);
    QString logFilePath() const;

    void setRulesBarVisible(bool visible);
    bool isRulesBarVisible() const;
    // The side by side view of the selected pair. On by default; hosts
    // with their own QJsonDiff turn it off and use data_selectionChanged.
    void setDiffViewVisible(bool visible);
    QJsonDiff *diffView() const { return mDiff; }
    // "Add files..." and "Add folders..." buttons. On by default.
    void setAddButtonsVisible(bool visible);

signals:
    void data_selectionChanged();
    void rulesChanged();

public slots:
    // Compare two files / the *.json files of two folders, paired by path.
    void addFiles(const QString &left, const QString &right);
    void addFolders(const QString &left, const QString &right);
    void addFilesDialog();
    void addFoldersDialog();
    // Compares every row again with the current rules.
    void recompareAll();
    // Save to the rules path, or ask where when there is none. False when
    // cancelled or failed.
    bool saveRulesInteractive();
    bool saveRulesAs();
    void editRulesDialog();

private:
    struct Row
    {
        QString description;
        QString requestedRuleSet;   // as given to addItem
        QString onlyIn;             // folder pair with one side missing: "left" or "right"
        QString json1;
        QString json2;
        QString usedRuleSet;
        QStringList differences;
        QStringList paths;          // rule path per difference
        QStringList ignored;        // what the rules hid (version 2)
        bool different = false;
        QString time;
    };

    QJsonObject mRules;
    QString mRulesPath;
    int mRulesVersion = 1;
    int mNewRulesVersion = 1;
    bool mRulesModified = false;
    QString mForcedRuleSet;
    bool mSwap = true;
    int mMaxRows = 0;
    bool mLogEnabled = false;
    QString mLogDir;
    QString mLogStamp;
    QList<Row> mRows;

    QToolButton *mRulesButton;
    QToolButton *mAddFilesButton;
    QToolButton *mAddFoldersButton;
    QToolButton *mClearButton;
    QToolButton *mSaveButton;
    QWidget *mRulesBar;
    QLineEdit *mRulesPathEdit;
    QComboBox *mRuleSetCombo;
    QLabel *mRulesStatus;
    QTableView *mTable;
    QStandardItemModel *mModel;
    QListView *mDiffList;
    QStandardItemModel *mDiffModel;
    QSplitter *mTopSplitter;
    QSplitter *mMainSplitter;
    QJsonDiff *mDiff;
    QWidget *mDiffHolder;

    void compareRow(Row &row) const;
    void appendRow(const Row &row);
    void showRow(int index);
    void writeLog(const Row &row) const;
    void updateRulesUi();
    void fillRuleSetCombo();
    void onSelectionChanged();
    void showContextMenu(const QPoint &pos);
    void showDiffMenu(const QPoint &pos);
    void showDifferences(int row);
    void applyRules(const QJsonObject &rules, int version, bool modified);
    int selectedRow() const;
};

#endif // QJSONCOMPARELIST_H
