#include "apptabs.h"
#include "httprequestconfig.h"
#include "preferences/preferences.h"
#include "qjsoncontainer.h"
#include "qjsondiff.h"

#include <QInputDialog>
#include <QMenu>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>

namespace
{
const char kKind[] = "appTabKind";
const char kWidget[] = "appTabWidget";
const char kPath[] = "appTabPath";
const char kLeftPath[] = "appTabLeftPath";
const char kRightPath[] = "appTabRightPath";
const char kArray[] = "Tabs/extra";
const char kEmpty[] = "{\"empty\":\"empty\"}";

QString kindName(AppTabs::Kind kind)
{
    return kind == AppTabs::Kind::Diff ? QStringLiteral("diff") : QStringLiteral("tree");
}

// Saved configs are what the container last had; no default headers merged.
void applyCurl(QJsonContainer *container, const QString &curl)
{
    if (!container || curl.isEmpty())
        return;
    bool ok = false;
    const HttpRequestConfig cfg = HttpRequestConfig::fromCurlText(curl, &ok);
    if (ok)
        container->setRequestConfig(cfg);
}
}

AppTabs::AppTabs(QTabWidget *tabs, QObject *parent)
    : QObject(parent), mTabs(tabs)
{
    mTabs->setTabsClosable(true);
    connect(mTabs, &QTabWidget::tabCloseRequested, this, [this](int index) { closeTab(index); });
    connect(mTabs, &QTabWidget::tabBarDoubleClicked, this, &AppTabs::askRename);
    mTabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(mTabs->tabBar(), &QWidget::customContextMenuRequested, this, &AppTabs::showTabMenu);
}

void AppTabs::adoptPinned(QWidget *page, QJsonContainer *tree)
{
    page->setProperty(kKind, int(Kind::Tree));
    page->setProperty(kWidget, QVariant::fromValue<QObject *>(tree));
    ++mPinned;
    hideCloseButton(mTabs->indexOf(page));
}

void AppTabs::adoptPinned(QWidget *page, QJsonDiff *diff)
{
    page->setProperty(kKind, int(Kind::Diff));
    page->setProperty(kWidget, QVariant::fromValue<QObject *>(diff));
    ++mPinned;
    hideCloseButton(mTabs->indexOf(page));
}

void AppTabs::hideCloseButton(int index)
{
    QTabBar *bar = mTabs->tabBar();
    for (QTabBar::ButtonPosition side : {QTabBar::LeftSide, QTabBar::RightSide})
    {
        if (QWidget *button = bar->tabButton(index, side))
        {
            button->hide();
            bar->setTabButton(index, side, nullptr);
            button->deleteLater();
        }
    }
}

QString AppTabs::nextTitle(Kind kind) const
{
    int count = 0;
    for (int i = 0; i < mTabs->count(); ++i)
        if (page(i)->property(kKind).toInt() == int(kind))
            ++count;
    return kind == Kind::Diff ? tr("Diff %1").arg(count + 1) : tr("Tree %1").arg(count + 1);
}

int AppTabs::addTab(Kind kind, const QString &title)
{
    auto *tabPage = new QWidget;
    tabPage->setProperty(kKind, int(kind));
    if (kind == Kind::Tree)
    {
        auto *tree = new QJsonContainer(tabPage);
        tree->setEditable(PREF_INST->editableSingleTree);
        tree->loadJson(QString(kEmpty));
        connect(tree, &QJsonContainer::sJsonFileLoaded, tabPage,
                [tabPage](const QString &path) { tabPage->setProperty(kPath, path); });
        tabPage->setProperty(kWidget, QVariant::fromValue<QObject *>(tree));
    }
    else
    {
        auto *diff = new QJsonDiff(tabPage);
        diff->setDiffEditable(PREF_INST->editableDiffView);
        diff->loadJsonLeft(QString(kEmpty));
        diff->loadJsonRight(QString(kEmpty));
        diff->expandIt();
        diff->setBrowseVisible(true);
        connect(diff, &QJsonDiff::sLeftJsonFileLoaded, tabPage,
                [tabPage](const QString &path) { tabPage->setProperty(kLeftPath, path); });
        connect(diff, &QJsonDiff::sRightJsonFileLoaded, tabPage,
                [tabPage](const QString &path) { tabPage->setProperty(kRightPath, path); });
        tabPage->setProperty(kWidget, QVariant::fromValue<QObject *>(diff));
    }
    const QString shown = title.isEmpty() ? nextTitle(kind) : title;
    return mTabs->addTab(tabPage, shown);
}

bool AppTabs::closeTab(int index)
{
    if (index < 0 || index >= mTabs->count() || isPinned(index))
        return false;
    QWidget *tabPage = mTabs->widget(index);
    mTabs->removeTab(index);
    delete tabPage;
    return true;
}

bool AppTabs::renameTab(int index, const QString &title)
{
    if (index < 0 || index >= mTabs->count() || isPinned(index) || title.trimmed().isEmpty())
        return false;
    mTabs->setTabText(index, title.trimmed());
    return true;
}

bool AppTabs::isPinned(int index) const
{
    return index >= 0 && index < mPinned;
}

QWidget *AppTabs::page(int index) const
{
    return mTabs->widget(index);
}

QJsonContainer *AppTabs::treeAt(int index) const
{
    QWidget *tabPage = page(index);
    if (!tabPage || tabPage->property(kKind).toInt() != int(Kind::Tree))
        return nullptr;
    return qobject_cast<QJsonContainer *>(tabPage->property(kWidget).value<QObject *>());
}

QJsonDiff *AppTabs::diffAt(int index) const
{
    QWidget *tabPage = page(index);
    if (!tabPage || tabPage->property(kKind).toInt() != int(Kind::Diff))
        return nullptr;
    return qobject_cast<QJsonDiff *>(tabPage->property(kWidget).value<QObject *>());
}

QList<QJsonContainer *> AppTabs::trees() const
{
    QList<QJsonContainer *> all;
    for (int i = 0; i < mTabs->count(); ++i)
        if (QJsonContainer *tree = treeAt(i))
            all << tree;
    return all;
}

QList<QJsonDiff *> AppTabs::diffs() const
{
    QList<QJsonDiff *> all;
    for (int i = 0; i < mTabs->count(); ++i)
        if (QJsonDiff *diff = diffAt(i))
            all << diff;
    return all;
}

void AppTabs::save(QSettings &settings) const
{
    settings.remove(kArray);
    settings.beginWriteArray(kArray);
    for (int i = mPinned; i < mTabs->count(); ++i)
    {
        settings.setArrayIndex(i - mPinned);
        QWidget *tabPage = page(i);
        settings.setValue("title", mTabs->tabText(i));
        if (QJsonContainer *tree = treeAt(i))
        {
            settings.setValue("kind", kindName(Kind::Tree));
            settings.setValue("path", tabPage->property(kPath).toString());
            settings.setValue("curl", tree->requestConfig().toCurlText());
        }
        else if (QJsonDiff *diff = diffAt(i))
        {
            settings.setValue("kind", kindName(Kind::Diff));
            settings.setValue("left_path", tabPage->property(kLeftPath).toString());
            settings.setValue("right_path", tabPage->property(kRightPath).toString());
            settings.setValue("left_curl", diff->left_cont->requestConfig().toCurlText());
            settings.setValue("right_curl", diff->right_cont->requestConfig().toCurlText());
        }
    }
    settings.endArray();
}

void AppTabs::load(QSettings &settings, bool restore)
{
    const int size = settings.beginReadArray(kArray);
    for (int i = 0; i < size; ++i)
    {
        settings.setArrayIndex(i);
        const QString kind = settings.value("kind").toString();
        if (kind != kindName(Kind::Tree) && kind != kindName(Kind::Diff))
            continue; // written by a newer version
        addTab(kind == kindName(Kind::Diff) ? Kind::Diff : Kind::Tree, settings.value("title").toString());
    }
    settings.endArray();
    if (restore)
        restoreContent(settings);
}

void AppTabs::restoreContent(QSettings &settings)
{
    const int size = settings.beginReadArray(kArray);
    int index = mPinned;
    for (int i = 0; i < size; ++i)
    {
        settings.setArrayIndex(i);
        const QString kind = settings.value("kind").toString();
        if (kind != kindName(Kind::Tree) && kind != kindName(Kind::Diff))
            continue;
        if (QJsonContainer *tree = treeAt(index); tree && kind == kindName(Kind::Tree))
        {
            applyCurl(tree, settings.value("curl").toString());
            const QString path = settings.value("path").toString();
            if (!path.isEmpty())
                tree->loadJsonFile(path);
        }
        else if (QJsonDiff *diff = diffAt(index); diff && kind == kindName(Kind::Diff))
        {
            applyCurl(diff->left_cont, settings.value("left_curl").toString());
            applyCurl(diff->right_cont, settings.value("right_curl").toString());
            const QString left = settings.value("left_path").toString();
            const QString right = settings.value("right_path").toString();
            if (!left.isEmpty())
                diff->loadLeftJsonFile(left);
            if (!right.isEmpty())
                diff->loadRightJsonFile(right);
        }
        ++index;
    }
    settings.endArray();
}

void AppTabs::askRename(int index)
{
    if (index < 0 || isPinned(index))
        return;
    bool ok = false;
    const QString title = QInputDialog::getText(mTabs, tr("Rename tab"), tr("Name:"),
                                                QLineEdit::Normal, mTabs->tabText(index), &ok);
    if (ok)
        renameTab(index, title);
}

void AppTabs::fillMenu(QMenu *menu)
{
    menu->addAction(tr("New &tree tab"), this, [this]() { mTabs->setCurrentIndex(addTab(Kind::Tree)); });
    menu->addAction(tr("New &diff tab"), this, [this]() { mTabs->setCurrentIndex(addTab(Kind::Diff)); });
    menu->addSeparator();
    QAction *rename = menu->addAction(tr("&Rename tab..."), this, [this]() { askRename(mTabs->currentIndex()); });
    QAction *close = menu->addAction(tr("&Close tab"), this, [this]() { closeTab(mTabs->currentIndex()); });
    connect(menu, &QMenu::aboutToShow, this, [this, rename, close]()
    {
        const bool canChange = !isPinned(mTabs->currentIndex());
        rename->setEnabled(canChange);
        close->setEnabled(canChange);
    });
}

void AppTabs::showTabMenu(const QPoint &pos)
{
    const int index = mTabs->tabBar()->tabAt(pos);
    QMenu menu;
    menu.addAction(tr("New &tree tab"), this, [this]() { mTabs->setCurrentIndex(addTab(Kind::Tree)); });
    menu.addAction(tr("New &diff tab"), this, [this]() { mTabs->setCurrentIndex(addTab(Kind::Diff)); });
    if (index >= 0 && !isPinned(index))
    {
        menu.addSeparator();
        menu.addAction(tr("&Rename tab..."), this, [this, index]() { askRename(index); });
        menu.addAction(tr("&Close tab"), this, [this, index]() { closeTab(index); });
    }
    menu.exec(mTabs->tabBar()->mapToGlobal(pos));
}
