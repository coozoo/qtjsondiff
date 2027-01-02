#ifndef APPTABS_H
#define APPTABS_H

#include <QObject>
#include <QList>
#include <QString>

class QJsonCompareList;
class QJsonContainer;
class QJsonDiff;
class QMenu;
class QPoint;
class QSettings;
class QTabWidget;
class QWidget;

/*
 * Tabs of the demo app. The first tabs are pinned: they come from
 * mainwindow.ui, keep their old settings keys and can't be closed.
 * Tabs the user adds can be renamed and closed; their layout is saved
 * under "Tabs/" (older versions don't read it), their files and request
 * configs come back with the "Restore on start" switch, like the pinned
 * ones.
 */
class AppTabs : public QObject
{
    Q_OBJECT

public:
    enum class Kind
    {
        Tree,
        Diff,
        List
    };

    explicit AppTabs(QTabWidget *tabs, QObject *parent = nullptr);

    // Marks an existing tab page (from the .ui) as pinned and tells what
    // it holds. Call for each pinned tab, in order, before load().
    void adoptPinned(QWidget *page, QJsonContainer *tree);
    void adoptPinned(QWidget *page, QJsonDiff *diff);

    int addTab(Kind kind, const QString &title = QString());
    bool closeTab(int index);
    bool renameTab(int index, const QString &title);
    bool isPinned(int index) const;
    int pinnedCount() const { return mPinned; }

    // What a tab holds; nullptr when the tab is of the other kind.
    QJsonContainer *treeAt(int index) const;
    QJsonDiff *diffAt(int index) const;
    QJsonCompareList *listAt(int index) const;
    QList<QJsonContainer *> trees() const;
    QList<QJsonDiff *> diffs() const;
    QList<QJsonCompareList *> lists() const;

    // Adds the pair shown in a diff tab as a row of the first compare
    // list tab (made when there is none). Returns that tab's index, -1
    // when index is not a diff tab.
    int addDiffToList(int index);

    // The added tabs (not the pinned ones).
    void save(QSettings &settings) const;
    // Recreates the added tabs; their files load only when restoreContent.
    void load(QSettings &settings, bool restoreContent);
    // Loads the saved files and request configs of the added tabs.
    void restoreContent(QSettings &settings);

    // "New ... tab", "Add current diff to compare list", rename / close.
    void fillMenu(QMenu *menu);

private:
    QTabWidget *mTabs;
    int mPinned = 0;

    QWidget *page(int index) const;
    void askRename(int index);
    void showTabMenu(const QPoint &pos);
    void hideCloseButton(int index);
    void addCloseButton(QWidget *tabPage);
    QString nextTitle(Kind kind) const;
    void addNewTabActions(QMenu *menu);
};

#endif // APPTABS_H
