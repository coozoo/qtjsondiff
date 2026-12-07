/* Author: Yuriy Kuzin
 */
#include "qjsoncomparelist.h"
#include "jsonrulecompare.h"
#include "rulecomparecli.h"
#include "qjsondiff.h"
#include "preferences/preferences.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QScrollBar>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStringListModel>
#include <QTableView>
#include <QTextStream>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
enum Column
{
    ColDescription,
    ColRuleSet,
    ColResult,
    ColJson1,
    ColJson2,
    ColTime,
    ColCount
};

QString preview(const QString &json)
{
    QString flat = json.simplified();
    if (flat.size() > 200)
        flat = flat.left(200) + QStringLiteral("...");
    return flat;
}

QString readText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

QToolButton *toolButton(QWidget *parent, const QString &themeIcon, const QString &text, const QString &tip)
{
    auto *button = new QToolButton(parent);
    const QIcon icon = QIcon::fromTheme(themeIcon);
    if (!icon.isNull())
        button->setIcon(icon);
    button->setText(text);
    button->setToolTip(tip);
    button->setToolButtonStyle(icon.isNull() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
    button->setAutoRaise(true);
    return button;
}
}

QJsonCompareList::QJsonCompareList(QWidget *parent)
    : QWidget(parent)
{
    mLogStamp = QDateTime::currentDateTime().toString(QStringLiteral("_dd.MM.yyyy_hh.mm.ss.zzz"));
    QWidget *host = parent ? parent : this;

    // top row: rules toggle, add buttons, clear
    auto *topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    mRulesButton = toolButton(host, QStringLiteral("format-justify-fill"), tr("No rules"),
                              tr("Show the rules bar: which rules apply, open, reload or reset them"));
    mRulesButton->setCheckable(true);
    mRulesButton->setObjectName(QStringLiteral("rules_toolButton"));
    mAddFilesButton = toolButton(host, QStringLiteral("document-open"), tr("Add files..."),
                                 tr("Compare two files and add the result as a row"));
    mAddFoldersButton = toolButton(host, QStringLiteral("folder-open"), tr("Add folders..."),
                                   tr("Compare two folders: their *.json files paired by path"));
    mClearButton = toolButton(host, QStringLiteral("edit-clear"), tr("Clear"), tr("Remove all rows"));
    topRow->addWidget(mRulesButton);
    topRow->addStretch();
    topRow->addWidget(mAddFilesButton);
    topRow->addWidget(mAddFoldersButton);
    topRow->addWidget(mClearButton);

    // rules bar
    mRulesBar = new QWidget(host);
    auto *barLayout = new QHBoxLayout(mRulesBar);
    barLayout->setContentsMargins(0, 0, 0, 0);
    mRulesPathEdit = new QLineEdit(mRulesBar);
    mRulesPathEdit->setPlaceholderText(tr("Rules file (comparerules.json format), Enter to load"));
    auto *openButton = toolButton(mRulesBar, QStringLiteral("document-open"), tr("Open..."), tr("Open a rules file"));
    auto *reloadButton = toolButton(mRulesBar, QStringLiteral("view-refresh"), tr("Reload"), tr("Read the rules file again"));
    auto *resetButton = toolButton(mRulesBar, QStringLiteral("edit-clear"), tr("Reset"), tr("No rules: compare everything"));
    mRuleSetCombo = new QComboBox(mRulesBar);
    mRuleSetCombo->setToolTip(tr("Rule set for every row. Automatic: the message's data.type "
                                 "when the rules have it, else \"default\""));
    mRulesStatus = new QLabel(mRulesBar);
    barLayout->addWidget(new QLabel(tr("Rules:"), mRulesBar));
    barLayout->addWidget(mRulesPathEdit, 1);
    barLayout->addWidget(openButton);
    barLayout->addWidget(reloadButton);
    barLayout->addWidget(resetButton);
    barLayout->addWidget(new QLabel(tr("Set:"), mRulesBar));
    barLayout->addWidget(mRuleSetCombo);
    barLayout->addWidget(mRulesStatus);
    mRulesBar->setVisible(false);

    // rows and the selected row's differences
    mModel = new QStandardItemModel(0, ColCount, this);
    mModel->setHorizontalHeaderLabels({tr("Description"), tr("Rule set"), tr("Result"),
                                       tr("Json1"), tr("Json2"), tr("Time")});
    mTable = new QTableView(host);
    mTable->setModel(mModel);
    mTable->verticalHeader()->setDefaultSectionSize(20);
    mTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mTable->setSelectionMode(QAbstractItemView::SingleSelection);
    mTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mTable->setContextMenuPolicy(Qt::CustomContextMenu);
    mTable->setColumnWidth(ColDescription, 160);
    mTable->setColumnWidth(ColRuleSet, 90);
    mTable->setColumnWidth(ColResult, 120);
    mTable->setColumnWidth(ColJson1, 200);
    mTable->setColumnWidth(ColJson2, 200);
    mTable->horizontalHeader()->setStretchLastSection(true);

    mDiffModel = new QStringListModel(this);
    mDiffList = new QListView(host);
    mDiffList->setModel(mDiffModel);
    mDiffList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mDiffList->setSelectionMode(QAbstractItemView::ExtendedSelection);

    mTopSplitter = new QSplitter(Qt::Horizontal, host);
    mTopSplitter->addWidget(mTable);
    mTopSplitter->addWidget(mDiffList);
    mTopSplitter->setStretchFactor(0, 3);
    mTopSplitter->setStretchFactor(1, 2);

    mDiffHolder = new QWidget(host);
    mDiff = new QJsonDiff(mDiffHolder);
    mDiff->setBrowseVisible(false);

    mMainSplitter = new QSplitter(Qt::Vertical, host);
    mMainSplitter->addWidget(mTopSplitter);
    mMainSplitter->addWidget(mDiffHolder);
    mMainSplitter->setStretchFactor(0, 1);
    mMainSplitter->setStretchFactor(1, 2);

    auto *layout = new QVBoxLayout;
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addLayout(topRow);
    layout->addWidget(mRulesBar);
    layout->addWidget(mMainSplitter, 1);
    host->setLayout(layout);

    connect(mRulesButton, &QToolButton::toggled, this, &QJsonCompareList::setRulesBarVisible);
    connect(mAddFilesButton, &QToolButton::clicked, this, &QJsonCompareList::addFilesDialog);
    connect(mAddFoldersButton, &QToolButton::clicked, this, &QJsonCompareList::addFoldersDialog);
    connect(mClearButton, &QToolButton::clicked, this, &QJsonCompareList::clear);
    connect(openButton, &QToolButton::clicked, this, [this]()
    {
        const QString start = mRulesPath.isEmpty() ? QDir::homePath() : QFileInfo(mRulesPath).absolutePath();
        const QString path = QFileDialog::getOpenFileName(this, tr("Open rules"), start,
                                                          tr("JSON (*.json);;All files (*)"));
        if (!path.isEmpty())
            loadRulesFile(path);
    });
    connect(reloadButton, &QToolButton::clicked, this, [this]()
    {
        if (!mRulesPathEdit->text().isEmpty())
            loadRulesFile(mRulesPathEdit->text());
    });
    connect(resetButton, &QToolButton::clicked, this, &QJsonCompareList::resetRules);
    connect(mRulesPathEdit, &QLineEdit::returnPressed, this, [this]()
    {
        if (!mRulesPathEdit->text().isEmpty())
            loadRulesFile(mRulesPathEdit->text());
    });
    connect(mRuleSetCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int index)
    {
        setRuleSet(mRuleSetCombo->itemData(index).toString());
    });
    connect(mTable->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &QJsonCompareList::onSelectionChanged);
    connect(mTable, &QWidget::customContextMenuRequested, this, &QJsonCompareList::showContextMenu);

    fillRuleSetCombo();
    updateRulesUi();
}

QJsonCompareList::~QJsonCompareList() = default;

void QJsonCompareList::compareRow(Row &row) const
{
    if (!row.onlyIn.isEmpty())
    {
        row.usedRuleSet.clear();
        row.differences = QStringList{row.onlyIn == QLatin1String("left") ? tr("Only in the left folder")
                                                                          : tr("Only in the right folder")};
        row.different = true;
        return;
    }
    QString used = mForcedRuleSet;
    if (used.isEmpty())
        used = row.requestedRuleSet.isEmpty() ? JsonRuleCompare::detectRuleSet(mRules, row.json1)
                                              : row.requestedRuleSet;
    JsonRuleCompare compare;
    compare.setjsonCompareRulesObj(mRules);
    compare.setenableSwapCompare(mSwap);
    compare.setjsontemplate1(row.json1);
    compare.setjsontemplate2(row.json2);
    compare.setfilterRule(used);
    compare.start();
    row.usedRuleSet = used;
    row.differences = compare.getdifflist();
    row.different = compare.getresult();
}

void QJsonCompareList::showRow(int index)
{
    const Row &row = mRows.at(index);
    const QString result = !row.different ? tr("equal")
                         : row.differences.size() == 1 ? tr("1 difference")
                                                       : tr("%1 differences").arg(row.differences.size());
    const QStringList texts{row.description, row.usedRuleSet, result,
                            preview(row.json1), preview(row.json2), row.time};
    const QColor color = PREF_INST->diffColor(row.different ? Huge : Identical);
    for (int column = 0; column < ColCount; ++column)
    {
        auto *item = new QStandardItem(texts.at(column));
        item->setBackground(color);
        if (column == ColRuleSet && row.usedRuleSet.isEmpty())
            item->setText(tr("none"));
        mModel->setItem(index, column, item);
    }
}

bool QJsonCompareList::addItem(const QString &description, const QString &ruleSet,
                               const QString &json1, const QString &json2)
{
    Row row;
    row.description = description;
    row.requestedRuleSet = ruleSet;
    row.json1 = json1;
    row.json2 = json2;
    row.time = QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz"));
    compareRow(row);
    appendRow(row);
    return row.different;
}

void QJsonCompareList::appendRow(const Row &row)
{
    QScrollBar *bar = mTable->verticalScrollBar();
    const bool atBottom = bar->value() == bar->maximum();
    mRows.append(row);
    showRow(int(mRows.size()) - 1);
    if (mMaxRows > 0)
    {
        while (mRows.size() > mMaxRows)
        {
            mRows.removeFirst();
            mModel->removeRow(0);
        }
    }
    if (row.different && mLogEnabled)
        writeLog(row);
    if (atBottom)
        mTable->scrollToBottom();
}

void QJsonCompareList::clear()
{
    mTable->clearSelection();
    mRows.clear();
    mModel->setRowCount(0);
    mDiffModel->setStringList(QStringList());
}

int QJsonCompareList::count() const
{
    return int(mRows.size());
}

int QJsonCompareList::selectedRow() const
{
    const QModelIndexList rows = mTable->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.first().row();
}

QString QJsonCompareList::getJson1() const
{
    const int row = selectedRow();
    return row < 0 ? QString() : mRows.at(row).json1;
}

QString QJsonCompareList::getJson2() const
{
    const int row = selectedRow();
    return row < 0 ? QString() : mRows.at(row).json2;
}

QStringList QJsonCompareList::differences(int row) const
{
    return row >= 0 && row < mRows.size() ? mRows.at(row).differences : QStringList();
}

bool QJsonCompareList::isDifferent(int row) const
{
    return row >= 0 && row < mRows.size() && mRows.at(row).different;
}

QString QJsonCompareList::ruleSetUsed(int row) const
{
    return row >= 0 && row < mRows.size() ? mRows.at(row).usedRuleSet : QString();
}

void QJsonCompareList::recompareAll()
{
    const int selected = selectedRow();
    for (int i = 0; i < mRows.size(); ++i)
    {
        compareRow(mRows[i]);
        showRow(i);
    }
    if (selected >= 0)
        mDiffModel->setStringList(mRows.at(selected).differences);
}

void QJsonCompareList::setRules(const QJsonObject &rules, const QString &sourcePath)
{
    mRules = rules;
    mRulesPath = sourcePath;
    if (!mForcedRuleSet.isEmpty() && !mRules.value(mForcedRuleSet).isObject())
        mForcedRuleSet.clear();
    mRulesStatus->setStyleSheet(QString());
    fillRuleSetCombo();
    updateRulesUi();
    recompareAll();
    emit rulesChanged();
}

QString QJsonCompareList::loadRulesFile(const QString &path)
{
    QString error;
    const QJsonObject rules = JsonRuleCompare::loadRulesFile(path, &error);
    if (!error.isEmpty())
    {
        mRulesPathEdit->setText(path);
        mRulesStatus->setText(error);
        mRulesStatus->setStyleSheet(QStringLiteral("color: red"));
        mRulesStatus->setToolTip(error);
        return error;
    }
    setRules(rules, path);
    return QString();
}

QString QJsonCompareList::loadDefaultRules(const QString &configFolder)
{
    QString used;
    const QJsonObject rules = JsonRuleCompare::loadRules(JsonRuleCompare::defaultRuleLocations(configFolder), &used);
    if (!used.isEmpty())
        setRules(rules, used);
    return used;
}

void QJsonCompareList::resetRules()
{
    setRules(QJsonObject());
}

void QJsonCompareList::setRuleSet(const QString &name)
{
    if (!name.isEmpty() && !mRules.value(name).isObject())
        return;
    if (name == mForcedRuleSet)
        return;
    mForcedRuleSet = name;
    updateRulesUi();
    recompareAll();
    emit rulesChanged();
}

void QJsonCompareList::fillRuleSetCombo()
{
    mRuleSetCombo->clear();
    mRuleSetCombo->addItem(tr("Automatic"), QString());
    QStringList names = mRules.keys();
    names.sort();
    for (const QString &name : std::as_const(names))
        if (mRules.value(name).isObject())
            mRuleSetCombo->addItem(name, name);
    mRuleSetCombo->setCurrentIndex(qMax(0, mRuleSetCombo->findData(mForcedRuleSet)));
}

void QJsonCompareList::updateRulesUi()
{
    mRulesPathEdit->setText(mRulesPath);
    mRuleSetCombo->setCurrentIndex(qMax(0, mRuleSetCombo->findData(mForcedRuleSet)));
    QFont font = mRulesButton->font();
    font.setBold(hasRules());
    mRulesButton->setFont(font);
    if (!hasRules())
    {
        mRulesButton->setText(tr("No rules"));
        mRulesStatus->setText(tr("everything is compared"));
        mRulesStatus->setToolTip(QString());
        return;
    }
    const QString name = mRulesPath.isEmpty() ? tr("rules") : QFileInfo(mRulesPath).fileName();
    const QString set = mForcedRuleSet.isEmpty() ? tr("auto") : mForcedRuleSet;
    mRulesButton->setText(tr("Rules: %1 (%2)").arg(name, set));
    mRulesStatus->setText(tr("%n rule set(s)", nullptr, int(mRules.size())));
    mRulesStatus->setToolTip(mRulesPath);
}

void QJsonCompareList::setSwapCompare(bool on)
{
    if (mSwap == on)
        return;
    mSwap = on;
    recompareAll();
}

void QJsonCompareList::setMaxRows(int rows)
{
    mMaxRows = qMax(0, rows);
    if (mMaxRows > 0)
        while (mRows.size() > mMaxRows)
        {
            mRows.removeFirst();
            mModel->removeRow(0);
        }
}

void QJsonCompareList::setLogEnabled(bool on)
{
    mLogEnabled = on;
}

void QJsonCompareList::setLogDir(const QString &dir)
{
    mLogDir = dir;
}

QString QJsonCompareList::logFilePath() const
{
    const QString dir = mLogDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/logs")
        : mLogDir;
    return dir + QStringLiteral("/diffResult") + mLogStamp + QStringLiteral(".log");
}

void QJsonCompareList::writeLog(const Row &row) const
{
    const QString path = logFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
    {
        qWarning() << "Cannot write diff log" << path << file.errorString();
        return;
    }
    QTextStream out(&file);
    out << QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy hh:mm:ss")) << " "
        << row.description << " " << row.usedRuleSet << " " << row.different << "\n"
        << row.json1 << "\n" << row.json2 << "\n" << row.differences.join(QLatin1Char('\n')) << "\n\n";
}

void QJsonCompareList::setRulesBarVisible(bool visible)
{
    mRulesBar->setVisible(visible);
    if (mRulesButton->isChecked() != visible)
        mRulesButton->setChecked(visible);
}

bool QJsonCompareList::isRulesBarVisible() const
{
    return !mRulesBar->isHidden();
}

void QJsonCompareList::setDiffViewVisible(bool visible)
{
    mDiffHolder->setVisible(visible);
}

void QJsonCompareList::setAddButtonsVisible(bool visible)
{
    mAddFilesButton->setVisible(visible);
    mAddFoldersButton->setVisible(visible);
}

void QJsonCompareList::onSelectionChanged()
{
    const int row = selectedRow();
    if (row < 0)
    {
        mDiffModel->setStringList(QStringList());
    }
    else
    {
        mDiffModel->setStringList(mRows.at(row).differences);
        if (!mDiffHolder->isHidden())
        {
            mDiff->loadJsonLeft(mRows.at(row).json1.isEmpty() ? QStringLiteral("{}") : mRows.at(row).json1);
            mDiff->loadJsonRight(mRows.at(row).json2.isEmpty() ? QStringLiteral("{}") : mRows.at(row).json2);
            mDiff->startComparison();
            mDiff->expandIt();
        }
    }
    emit data_selectionChanged();
}

void QJsonCompareList::addFilesDialog()
{
    const QString left = QFileDialog::getOpenFileName(this, tr("Left (json1)"), QString(),
                                                      tr("JSON (*.json);;All files (*)"));
    if (left.isEmpty())
        return;
    const QString right = QFileDialog::getOpenFileName(this, tr("Right (json2)"), QFileInfo(left).absolutePath(),
                                                       tr("JSON (*.json);;All files (*)"));
    if (!right.isEmpty())
        addFiles(left, right);
}

void QJsonCompareList::addFiles(const QString &left, const QString &right)
{
    addItem(QFileInfo(left).fileName() + QStringLiteral(" <-> ") + QFileInfo(right).fileName(),
            QString(), readText(left), readText(right));
}

void QJsonCompareList::addFoldersDialog()
{
    const QString left = QFileDialog::getExistingDirectory(this, tr("Left folder (json1)"));
    if (left.isEmpty())
        return;
    const QString right = QFileDialog::getExistingDirectory(this, tr("Right folder (json2)"),
                                                            QFileInfo(left).absolutePath());
    if (!right.isEmpty())
        addFolders(left, right);
}

void QJsonCompareList::addFolders(const QString &left, const QString &right)
{
    for (const RuleCompareCli::Pair &pair : RuleCompareCli::pairFolders(left, right))
    {
        if (!pair.left.isEmpty() && !pair.right.isEmpty())
        {
            addItem(pair.name, QString(), readText(pair.left), readText(pair.right));
            continue;
        }
        Row row;
        row.description = pair.name;
        row.onlyIn = pair.left.isEmpty() ? QStringLiteral("right") : QStringLiteral("left");
        row.json1 = pair.left.isEmpty() ? QString() : readText(pair.left);
        row.json2 = pair.right.isEmpty() ? QString() : readText(pair.right);
        row.time = QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz"));
        compareRow(row);
        appendRow(row);
    }
}

void QJsonCompareList::showContextMenu(const QPoint &pos)
{
    const int row = mTable->indexAt(pos).row();
    QMenu menu;
    QAction *copy = menu.addAction(tr("Copy differences"));
    copy->setEnabled(row >= 0);
    QAction *remove = menu.addAction(tr("Remove row"));
    remove->setEnabled(row >= 0);
    menu.addSeparator();
    QAction *clearAll = menu.addAction(tr("Clear"));
    QAction *log = menu.addAction(tr("Enable Log"));
    log->setCheckable(true);
    log->setChecked(mLogEnabled);
    QAction *openLogs = menu.addAction(tr("Open log folder"));

    QAction *chosen = menu.exec(mTable->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    if (chosen == copy)
    {
        QApplication::clipboard()->setText(mRows.at(row).differences.join(QLatin1Char('\n')));
    }
    else if (chosen == remove)
    {
        mRows.removeAt(row);
        mModel->removeRow(row);
    }
    else if (chosen == clearAll)
    {
        clear();
    }
    else if (chosen == log)
    {
        setLogEnabled(log->isChecked());
    }
    else if (chosen == openLogs)
    {
        const QString dir = QFileInfo(logFilePath()).absolutePath();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }
}
