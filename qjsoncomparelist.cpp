/* Author: Yuriy Kuzin
 */
#include "qjsoncomparelist.h"
#include "jsonrulecompare.h"
#include "rulecomparecli.h"
#include "qjsondiff.h"
#include "jsonsyntaxhighlighter.h"
#include "preferences/preferences.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextCursor>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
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
#include <QTableView>
#include <QTextStream>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
const int PathRole = Qt::UserRole + 1;
const int IgnoredRole = Qt::UserRole + 2;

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

// A double click on a splitter's handle collapses the smaller side, the
// next one brings back the sizes it had.
class HandleToggle : public QObject
{
public:
    explicit HandleToggle(QSplitter *splitter)
        : QObject(splitter), mSplitter(splitter)
    {
        splitter->handle(1)->installEventFilter(this);
        splitter->handle(1)->setToolTip(QCoreApplication::translate("QJsonCompareList",
                                                                    "Double click to hide or show"));
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::MouseButtonDblClick)
            return QObject::eventFilter(watched, event);
        const QList<int> sizes = mSplitter->sizes();
        if (sizes.contains(0))
        {
            mSplitter->setSizes(mRestore.isEmpty() ? QList<int>{1, 1} : mRestore);
        }
        else
        {
            mRestore = sizes;
            const int total = sizes.at(0) + sizes.at(1);
            mSplitter->setSizes(sizes.at(0) <= sizes.at(1) ? QList<int>{0, total} : QList<int>{total, 0});
        }
        return true;
    }

private:
    QSplitter *mSplitter;
    QList<int> mRestore;
};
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
    auto *editButton = toolButton(mRulesBar, QStringLiteral("document-edit"), tr("Edit..."),
                                  tr("The whole rules file as JSON"));
    mSaveButton = toolButton(mRulesBar, QStringLiteral("document-save"), tr("Save"),
                             tr("Write the rules to their file (the arrow: save as)"));
    auto *saveMenu = new QMenu(mSaveButton);
    saveMenu->addAction(tr("Save as..."), this, [this]() { saveRulesAs(); });
    mSaveButton->setMenu(saveMenu);
    mSaveButton->setPopupMode(QToolButton::MenuButtonPopup);
    mRuleSetCombo = new QComboBox(mRulesBar);
    mRuleSetCombo->setToolTip(tr("Rule set for every row. Automatic: the message's data.type "
                                 "when the rules have it, else \"default\""));
    mRulesStatus = new QLabel(mRulesBar);
    barLayout->addWidget(new QLabel(tr("Rules:"), mRulesBar));
    barLayout->addWidget(mRulesPathEdit, 1);
    barLayout->addWidget(openButton);
    barLayout->addWidget(reloadButton);
    barLayout->addWidget(resetButton);
    barLayout->addWidget(editButton);
    barLayout->addWidget(mSaveButton);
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
    mTable->setColumnWidth(ColResult, 170);
    mTable->setColumnWidth(ColJson1, 200);
    mTable->setColumnWidth(ColJson2, 200);
    mTable->horizontalHeader()->setStretchLastSection(true);

    mDiffModel = new QStandardItemModel(this);
    mDiffList = new QListView(host);
    mDiffList->setModel(mDiffModel);
    mDiffList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mDiffList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mDiffList->setContextMenuPolicy(Qt::CustomContextMenu);
    mDiffList->setToolTip(tr("Right click a difference to make a rule for it"));

    mTopSplitter = new QSplitter(Qt::Horizontal, host);
    mTopSplitter->addWidget(mTable);
    mTopSplitter->addWidget(mDiffList);
    mTopSplitter->setStretchFactor(0, 3);
    mTopSplitter->setStretchFactor(1, 2);
    new HandleToggle(mTopSplitter);

    mDiffHolder = new QWidget(host);
    mDiff = new QJsonDiff(mDiffHolder);
    mDiff->setBrowseVisible(true);
    mDiff->loadJsonLeft(QStringLiteral("{}"));
    mDiff->loadJsonRight(QStringLiteral("{}"));

    mMainSplitter = new QSplitter(Qt::Vertical, host);
    mMainSplitter->addWidget(mTopSplitter);
    mMainSplitter->addWidget(mDiffHolder);
    mMainSplitter->setStretchFactor(0, 1);
    mMainSplitter->setStretchFactor(1, 2);
    new HandleToggle(mMainSplitter);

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
    connect(editButton, &QToolButton::clicked, this, &QJsonCompareList::editRulesDialog);
    connect(mSaveButton, &QToolButton::clicked, this, [this]() { saveRulesInteractive(); });
    connect(mDiffList, &QWidget::customContextMenuRequested, this, &QJsonCompareList::showDiffMenu);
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
        row.paths = QStringList{QString()};
        row.ignored.clear();
        row.different = true;
        return;
    }
    QString used = mForcedRuleSet;
    if (used.isEmpty())
        used = row.requestedRuleSet.isEmpty() ? JsonRuleCompare::detectRuleSet(mRules, row.json1)
                                              : row.requestedRuleSet;
    JsonRuleCompare compare;
    compare.setjsonCompareRulesObj(mRules);
    compare.setrulesVersion(mRulesVersion);
    compare.setenableSwapCompare(mSwap);
    compare.setjsontemplate1(row.json1);
    compare.setjsontemplate2(row.json2);
    compare.setfilterRule(used);
    compare.start();
    row.usedRuleSet = used;
    row.differences = compare.getdifflist();
    row.paths = compare.getdiffpaths();
    row.ignored = compare.getignoredlist();
    row.different = compare.getresult();
}

void QJsonCompareList::showRow(int index)
{
    const Row &row = mRows.at(index);
    QString result = !row.different ? tr("equal")
                   : row.differences.size() == 1 ? tr("1 difference")
                                                 : tr("%1 differences").arg(row.differences.size());
    if (!row.ignored.isEmpty())
        result += tr(", %1 ignored").arg(row.ignored.size());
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
    mDiffModel->clear();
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

QStringList QJsonCompareList::differencePaths(int row) const
{
    return row >= 0 && row < mRows.size() ? mRows.at(row).paths : QStringList();
}

QStringList QJsonCompareList::ignored(int row) const
{
    return row >= 0 && row < mRows.size() ? mRows.at(row).ignored : QStringList();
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
        showDifferences(selected);
}

void QJsonCompareList::showDifferences(int index)
{
    mDiffModel->clear();
    if (index < 0 || index >= mRows.size())
        return;
    const Row &row = mRows.at(index);
    for (int i = 0; i < row.differences.size(); ++i)
    {
        auto *item = new QStandardItem(row.differences.at(i));
        item->setToolTip(row.differences.at(i));
        item->setData(row.paths.value(i), PathRole);
        item->setData(false, IgnoredRole);
        mDiffModel->appendRow(item);
    }
    for (const QString &line : row.ignored)
    {
        auto *item = new QStandardItem(line);
        item->setToolTip(line);
        item->setData(true, IgnoredRole);
        item->setForeground(QColor(Qt::gray));
        QFont font = item->font();
        font.setItalic(true);
        item->setFont(font);
        mDiffModel->appendRow(item);
    }
}

void QJsonCompareList::setRules(const QJsonObject &rules, const QString &sourcePath, int version)
{
    mRulesPath = sourcePath;
    applyRules(rules, version, false);
}

void QJsonCompareList::applyRules(const QJsonObject &rules, int version, bool modified)
{
    mRules = rules;
    // no rules: compare the way new rules will be made
    mRulesVersion = mRules.isEmpty() && !modified ? mNewRulesVersion : version;
    mRulesModified = modified;
    if (!mForcedRuleSet.isEmpty() && !mRules.value(mForcedRuleSet).isObject())
        mForcedRuleSet.clear();
    mRulesStatus->setStyleSheet(QString());
    fillRuleSetCombo();
    updateRulesUi();
    recompareAll();
    emit rulesChanged();
}

void QJsonCompareList::setNewRulesVersion(int version)
{
    mNewRulesVersion = qBound(1, version, JsonRuleCompare::newestRulesVersion());
    if (mRules.isEmpty() && !mRulesModified && mRulesVersion != mNewRulesVersion)
    {
        mRulesVersion = mNewRulesVersion;
        recompareAll();
    }
}

bool QJsonCompareList::addRule(const QString &path, const QString &flag, const QString &ruleSet)
{
    static const QStringList flags{"ignoreValue", "ignoreExistence", "ignoreArrObjSize", "skip",
                                   "canBeNull", "canBeString", "canBeNumber", "canBeBool"};
    if (path.isEmpty() || !flags.contains(flag))
        return false;
    QString set = ruleSet;
    if (set.isEmpty())
        set = mForcedRuleSet.isEmpty() ? QStringLiteral("default") : mForcedRuleSet;
    QJsonObject rules = mRules;
    QJsonObject setObject = rules.value(set).toObject();
    QJsonObject entry = setObject.value(path).toObject();
    entry.insert(flag, true);
    setObject.insert(path, entry);
    rules.insert(set, setObject);
    applyRules(rules, mRulesVersion, true);
    return true;
}

QString QJsonCompareList::saveRules(const QString &path)
{
    QJsonObject root;
    if (mRulesVersion > 1)
        root.insert(QStringLiteral("version"), mRulesVersion);
    root.insert(QStringLiteral("rules"), mRules);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return QStringLiteral("%1: %2").arg(path, file.errorString());
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.flush())
        return QStringLiteral("%1: %2").arg(path, file.errorString());
    mRulesPath = path;
    mRulesModified = false;
    updateRulesUi();
    emit rulesChanged();
    return QString();
}

bool QJsonCompareList::saveRulesInteractive()
{
    if (mRulesPath.isEmpty() || mRulesPath.startsWith(QLatin1Char(':')))
        return saveRulesAs();
    const QString error = saveRules(mRulesPath);
    if (!error.isEmpty())
        QMessageBox::warning(this, tr("Save rules"), error);
    return error.isEmpty();
}

bool QJsonCompareList::saveRulesAs()
{
    const QString start = mRulesPath.isEmpty() || mRulesPath.startsWith(QLatin1Char(':'))
                              ? QDir::homePath() + QStringLiteral("/comparerules.json")
                              : mRulesPath;
    const QString path = QFileDialog::getSaveFileName(this, tr("Save rules"), start,
                                                      tr("JSON (*.json);;All files (*)"));
    if (path.isEmpty())
        return false;
    const QString error = saveRules(path);
    if (!error.isEmpty())
        QMessageBox::warning(this, tr("Save rules"), error);
    return error.isEmpty();
}

void QJsonCompareList::editRulesDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Rules"));
    dialog.resize(700, 600);
    auto *layout = new QVBoxLayout(&dialog);
    auto *help = new QLabel(tr("\"version\": 1 paths carry types, \"version\": 2 paths are plain "
                               "(key.sub[3]), [x] is any index, * any key."), &dialog);
    help->setWordWrap(true);
    auto *editor = new QPlainTextEdit(&dialog);
    editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    new JsonSyntaxHighlighter(editor->document());
    QJsonObject root;
    root.insert(QStringLiteral("version"), mRulesVersion);
    root.insert(QStringLiteral("rules"), mRules);
    editor->setPlainText(QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented)));
    auto *error = new QLabel(&dialog);
    error->setStyleSheet(QStringLiteral("color: red"));
    error->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(help);
    layout->addWidget(editor, 1);
    layout->addWidget(error);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, &dialog, [&]()
    {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(editor->toPlainText().toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError)
        {
            error->setText(tr("%1 at offset %2").arg(parseError.errorString()).arg(parseError.offset));
            QTextCursor cursor = editor->textCursor();
            cursor.setPosition(parseError.offset);
            editor->setTextCursor(cursor);
            return;
        }
        const QJsonValue rules = doc.object().value(QStringLiteral("rules"));
        const int version = doc.object().value(QStringLiteral("version")).toInt(1);
        if (!rules.isObject())
        {
            error->setText(tr("There is no \"rules\" object"));
            return;
        }
        if (version < 1 || version > JsonRuleCompare::newestRulesVersion())
        {
            error->setText(tr("Version %1 is not known; 1 or %2").arg(version).arg(JsonRuleCompare::newestRulesVersion()));
            return;
        }
        if (rules.toObject() != mRules || version != mRulesVersion)
            applyRules(rules.toObject(), version, true);
        dialog.accept();
    });
    dialog.exec();
}

QString QJsonCompareList::loadRulesFile(const QString &path)
{
    QString error;
    int version = 1;
    const QJsonObject rules = JsonRuleCompare::loadRulesFile(path, &error, &version);
    if (!error.isEmpty())
    {
        mRulesPathEdit->setText(path);
        mRulesStatus->setText(error);
        mRulesStatus->setStyleSheet(QStringLiteral("color: red"));
        mRulesStatus->setToolTip(error);
        return error;
    }
    setRules(rules, path, version);
    return QString();
}

QString QJsonCompareList::loadDefaultRules(const QString &configFolder)
{
    QString used;
    int version = 1;
    const QJsonObject rules = JsonRuleCompare::loadRules(JsonRuleCompare::defaultRuleLocations(configFolder),
                                                         &used, nullptr, &version);
    if (!used.isEmpty())
        setRules(rules, used, version);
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
    mSaveButton->setEnabled(hasRules() || mRulesModified);
    if (!hasRules() && !mRulesModified)
    {
        mRulesButton->setText(tr("No rules"));
        mRulesStatus->setText(tr("everything is compared"));
        mRulesStatus->setToolTip(QString());
        return;
    }
    QString name = mRulesPath.isEmpty() ? tr("unsaved") : QFileInfo(mRulesPath).fileName();
    if (mRulesModified)
        name += QLatin1Char('*');
    const QString set = mForcedRuleSet.isEmpty() ? tr("auto") : mForcedRuleSet;
    mRulesButton->setText(tr("Rules: %1 (%2)").arg(name, set));
    mRulesStatus->setText(tr("v%1, %2 set(s)").arg(mRulesVersion).arg(mRules.size()));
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
        mDiffModel->clear();
    }
    else
    {
        showDifferences(row);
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

void QJsonCompareList::showDiffMenu(const QPoint &pos)
{
    const QModelIndex index = mDiffList->indexAt(pos);
    if (!index.isValid())
        return;
    const QString path = index.data(PathRole).toString();
    const bool ignored = index.data(IgnoredRole).toBool();
    const int row = selectedRow();
    QString set = row >= 0 ? mRows.at(row).usedRuleSet : QString();

    QMenu menu;
    menu.addAction(tr("Copy"), this, [index]() { QApplication::clipboard()->setText(index.data().toString()); });
    if (!path.isEmpty())
        menu.addAction(tr("Copy path"), this, [path]() { QApplication::clipboard()->setText(path); });
    if (!ignored && !path.isEmpty())
    {
        const QString target = set.isEmpty() ? (mForcedRuleSet.isEmpty() ? QStringLiteral("default") : mForcedRuleSet)
                                             : set;
        const auto addFlags = [this, target](QMenu *sub, const QString &rulePath) {
            const QList<QPair<QString, QString>> choices{
                {tr("Ignore the value"), "ignoreValue"},
                {tr("Ignore when it is missing"), "ignoreExistence"},
                {tr("Ignore the array size"), "ignoreArrObjSize"},
                {tr("Skip it and everything inside"), "skip"},
                {tr("May be null"), "canBeNull"},
                {tr("May be a string"), "canBeString"},
                {tr("May be a number"), "canBeNumber"},
                {tr("May be true/false"), "canBeBool"}};
            for (const auto &choice : choices)
            {
                const QString flag = choice.second;
                sub->addAction(choice.first, this, [this, rulePath, flag, target]() { addRule(rulePath, flag, target); });
            }
        };
        menu.addSeparator();
        addFlags(menu.addMenu(tr("Rule in \"%1\" for %2").arg(target, path)), path);
        const QString any = JsonRuleCompare::anyIndexPath(path);
        if (any != path)
            addFlags(menu.addMenu(tr("Rule in \"%1\" for any index: %2").arg(target, any)), any);
    }
    menu.exec(mDiffList->viewport()->mapToGlobal(pos));
}
