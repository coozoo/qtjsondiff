/* Author: Yuriy Kuzin
 */
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "preferences/preferences.h"
#include "preferences/preferencesdialog.h"
#include "httprequestconfig.h"
#include "update/updater.h"
#include "icons.h"
#include "qjsoncomparelist.h"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>
#include <QVersionNumber>

namespace
{
const char kRepository[] = "https://github.com/coozoo/qtjsondiff";
const char kIssues[] = "https://github.com/coozoo/qtjsondiff/issues";
// to the README, which anyone can check, not to a fund: a link in the program could be swapped
const char kSupportUkraine[] = "https://github.com/coozoo/qtjsondiff#support-ukraine";
// settings of the update check
const char kCheckForUpdates[] = "updates/check";
const char kLastUpdateCheck[] = "updates/lastCheck";
const char kSkippedRelease[] = "updates/skipped";
}

// Parse a cURL command string and hand the config to the given
// container. Text can be inline (from --config) or file-loaded
// (from --config-file); the CLI parser has already resolved the
// source. When noHttpDefaults is false, any default header the
// parsed cURL DIDN'T set is appended - so users don't lose gzip
// decompression just because they wrote a short --config.
static void applyCliConfigToContainer(QJsonContainer *container,
                                      const QString &curlText,
                                      bool noHttpDefaults)
{
    if (!container || curlText.isEmpty()) return;
    bool ok = false;
    HttpRequestConfig cfg = HttpRequestConfig::fromCurlText(curlText, &ok);
    if (!ok)
        {
            qWarning() << "CLI config did not parse as a cURL command";
            return;
        }

    if (!noHttpDefaults)
        {
            const HttpRequestConfig d = HttpRequestConfig::defaults();
            for (const auto &defHdr : d.headers)
                {
                    bool userSetIt = false;
                    for (const auto &userHdr : cfg.headers)
                        {
                            if (userHdr.first.compare(defHdr.first,
                                                      Qt::CaseInsensitive) == 0)
                                {
                                    userSetIt = true;
                                    break;
                                }
                        }
                    if (!userSetIt)
                        cfg.headers.append(defHdr);
                }
        }

    container->setRequestConfig(cfg);
}


MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->tabWidget->setCurrentIndex(PREF_INST->activeTabIndex);
    ui->tabWidget->setTabPosition(static_cast<QTabWidget::TabPosition>(PREF_INST->tabsPosition));
    //ui->tabWidget->setTabPosition(QTabWidget::TabPosition::East);
    ui->openLast_action->setChecked(PREF_INST->restoreOnStart);
    // only a newer release shows in the status bar
    ui->statusBar->hide();
    connect(ui->openLast_action, &QAction::toggled, this, &MainWindow::openLast_action_toggled);

    messageJsonCont = new QJsonContainer(ui->jsonview_tab);
    messageJsonCont->setEditable(PREF_INST->editableSingleTree);
    //messageJsonCont->setBrowseVisible(false);
    messageJsonCont->loadJson(QString("{\"empty\":\"empty\"}"));
    differ = new QJsonDiff(ui->compare_tab);
    differ->setDiffEditable(PREF_INST->editableDiffView);
    // Live update: the Preferences dialog toggles checkboxes and emits
    // editModeChanged so we re-apply without restart.
    connect(PREF_INST, &Preferences::editModeChanged, this, [this]()
    {
        for (QJsonContainer *tree : m_tabs->trees())
            tree->setEditable(PREF_INST->editableSingleTree);
        for (QJsonDiff *diff : m_tabs->diffs())
            diff->setDiffEditable(PREF_INST->editableDiffView);
    });
    QJsonDocument data22 = QJsonDocument::fromJson("{\"empty\":\"empty\"}");
    differ->loadJsonLeft(data22);
    QJsonDocument data11 = QJsonDocument::fromJson("{\"empty\":\"empty\"}");
    differ->loadJsonRight(data11);
    differ->expandIt();
    differ->setBrowseVisible(true);

    connect(messageJsonCont, &QJsonContainer::sJsonFileLoaded, this, &MainWindow::containerFileLoaded);
    connect(differ, &QJsonDiff::sRightJsonFileLoaded, this, &MainWindow::differRightFileLoaded);
    connect(differ, &QJsonDiff::sLeftJsonFileLoaded, this, &MainWindow::differLeftFileLoaded);
    connect(ui->actionPreferences, &QAction::triggered,
            this, &MainWindow::actionPreferences_triggered);

    // loadLastPaths is NOT called here anymore. main.cpp calls it
    // only when the CLI gave no files, so `qtjsondiff URL` loads
    // just that URL and no previous-session fetches race with it.

    // the two .ui tabs stay first and keep their settings; added tabs follow
    m_tabs = new AppTabs(ui->tabWidget, this);
    m_tabs->adoptPinned(ui->jsonview_tab, messageJsonCont);
    m_tabs->adoptPinned(ui->compare_tab, differ);
    {
        QSettings settings;
        m_tabs->load(settings, false);
    }
    ui->tabWidget->setCurrentIndex(PREF_INST->activeTabIndex);
    m_tabs->fillMenu(ui->menuBar->addMenu(tr("&Tabs")));

    restoreGeometry(PREF_INST->mainWindowGeometry);
    restoreState(PREF_INST->mainWindowState);

    createHelpMenu();
}

void MainWindow::loadLastPathsIfEnabled()
{
    if (ui->openLast_action->isChecked())
        {
            loadLastPaths();
        }
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setDisplayMode(const QStringList &files,
                                const QString &configCurl,
                                const QString &leftConfigCurl,
                                const QString &rightConfigCurl,
                                bool noHttpDefaults) {
    if (files.size() == 1) {
        ui->tabWidget->setCurrentWidget(ui->jsonview_tab);
        // Apply the config BEFORE loadJsonFile so if the target is a
        // URL, the very first request already carries the user's
        // custom method/headers/body.
        applyCliConfigToContainer(messageJsonCont, configCurl, noHttpDefaults);
        messageJsonCont->loadJsonFile(files.at(0));
    }
    else if (files.size() == 2) {
        ui->tabWidget->setCurrentWidget(ui->compare_tab);
        applyCliConfigToContainer(differ->left_cont,  leftConfigCurl,  noHttpDefaults);
        applyCliConfigToContainer(differ->right_cont, rightConfigCurl, noHttpDefaults);
        differ->loadLeftJsonFile(files.at(0));
        differ->loadRightJsonFile(files.at(1));
    }
}

void MainWindow::containerFileLoaded(const QString &path)
{
    qDebug() << "Container got new file: " << path;
    PREF_INST->jsonContainerPath = path;
}

void MainWindow::differLeftFileLoaded(const QString &path)
{
    qDebug() << "Differ left container got new file: " << path;
    PREF_INST->differLeftPath = path;
}

void MainWindow::differRightFileLoaded(const QString &path)
{
    qDebug() << "Differ right container got new file: " << path;
    PREF_INST->differRightPath = path;
}

void MainWindow::loadLastPaths()
{
    // Apply the persisted per-container cURL config BEFORE loadJsonFile
    // so a URL fetch on startup carries the user's method / headers /
    // body from the previous session - same ordering rule the CLI path
    // uses in setDisplayMode. noHttpDefaults=true here: what we saved
    // is exactly what the container last had (toCurlText), no need to
    // re-merge factory GET headers.
    applyCliConfigToContainer(differ->left_cont,
                              PREF_INST->differLeftCurl,  true);
    applyCliConfigToContainer(differ->right_cont,
                              PREF_INST->differRightCurl, true);
    applyCliConfigToContainer(messageJsonCont,
                              PREF_INST->jsonContainerCurl, true);

    differ->loadLeftJsonFile(PREF_INST->differLeftPath);
    differ->loadRightJsonFile(PREF_INST->differRightPath);
    messageJsonCont->loadJsonFile(PREF_INST->jsonContainerPath);

    QSettings settings;
    m_tabs->restoreContent(settings);
}

void MainWindow::openLast_action_toggled(bool state)
{
    PREF_INST->restoreOnStart = state;
    if (state)
        {
            loadLastPaths();
        }

}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // rules made in a compare list live only in memory until saved
    for (QJsonCompareList *list : m_tabs->lists())
        {
            if (!list->isRulesModified())
                continue;
            const auto answer = QMessageBox::question(this, tr("Unsaved rules"),
                tr("The rules of a compare list were changed and not saved. Save them?"),
                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
            if (answer == QMessageBox::Cancel
                    || (answer == QMessageBox::Save && !list->saveRulesInteractive()))
                {
                    event->ignore();
                    return;
                }
        }

    PREF_INST->activeTabIndex = ui->tabWidget->currentIndex();
    PREF_INST->mainWindowGeometry = saveGeometry();
    PREF_INST->mainWindowState = saveState();

    // Snapshot each container's current HTTP request config as cURL
    // text. Default GETs serialize to a bare "curl -X GET" - fine to
    // save; loadLastPaths re-parses it back to defaults() shape.
    // Rides on save() below, gated by the same "Restore on start"
    // toggle at load time.
    if (messageJsonCont)
        PREF_INST->jsonContainerCurl =
            messageJsonCont->requestConfig().toCurlText();
    if (differ)
        {
            if (differ->left_cont)
                PREF_INST->differLeftCurl =
                    differ->left_cont->requestConfig().toCurlText();
            if (differ->right_cont)
                PREF_INST->differRightCurl =
                    differ->right_cont->requestConfig().toCurlText();
        }

    PREF_INST->save();
    {
        QSettings settings;
        m_tabs->save(settings);
    }

    QMainWindow::closeEvent(event);
}

void MainWindow::actionPreferences_triggered()
{
    PreferencesDialog d;
    d.exec();
    ui->tabWidget->setTabPosition(static_cast<QTabWidget::TabPosition>(PREF_INST->tabsPosition));
    for (QJsonContainer *tree : m_tabs->trees())
        tree->showJsonButtonPosition();
    for (QJsonDiff *diff : m_tabs->diffs())
        diff->showJsonButtonPosition();
}

void MainWindow::createHelpMenu()
{
    // Help menu (as in trackrideviz and androidprocmon)
    QMenu *helpMenu = ui->menuBar->addMenu(tr("&Help"));
    const auto addLink = [this, helpMenu](const QIcon &icon, const QString &text, const char *url)
    {
        connect(helpMenu->addAction(icon, text), &QAction::triggered, this,
                [url]() { QDesktopServices::openUrl(QUrl(QString::fromLatin1(url))); });
    };
    connect(helpMenu->addAction(Icons::named("help-about"), tr("&About")), &QAction::triggered,
            this, &MainWindow::showAbout);
    connect(helpMenu->addAction(Icons::named("view-refresh"), tr("Check for &updates...")),
            &QAction::triggered, this, [this]() { checkForUpdates(true); });
    m_updateAction = helpMenu->addAction(Icons::named("go-next"), QString());
    m_updateAction->setVisible(false);
    connect(m_updateAction, &QAction::triggered, this, &MainWindow::showNewRelease);
    // only a release build looks by itself, so only there can it be turned off
    if (!ReleaseCheck::currentTag().isEmpty())
        {
            QAction *daily = helpMenu->addAction(tr("Look for updates once a &day"));
            daily->setCheckable(true);
            daily->setChecked(QSettings().value(kCheckForUpdates, true).toBool());
            connect(daily, &QAction::toggled, this, [](bool on) { QSettings().setValue(kCheckForUpdates, on); });
        }
    helpMenu->addSeparator();
    addLink(Icons::named("dialog-warning"), tr("Report a &problem"), kIssues);
    addLink(QIcon(":/images/flag-ukraine.png"), tr("Support &Ukraine"), kSupportUkraine);
    helpMenu->addSeparator();
    connect(helpMenu->addAction(tr("About &Qt")), &QAction::triggered, qApp, &QApplication::aboutQt);

    // a newer release: a link in the status bar and an entry in Help, nothing that pops up
    m_releaseCheck = new ReleaseCheck(this);
    connect(m_releaseCheck, &ReleaseCheck::newer, this, [this](const ReleaseCheck::Release &release)
    {
        m_newRelease = release;
        const bool skipped = release.tag == QSettings().value(kSkippedRelease).toString();
        if (!skipped || m_updateAsked)
            {
                m_updateLabel->setText(QString("<a href=\"#\">%1</a>").arg(tr("Version %1 is available").arg(release.version)));
                m_updateAction->setText(tr("Update to version %1...").arg(release.version));
                setUpdateShown(true);
            }
        if (m_updateAsked)
            {
                showNewRelease();
            }
    });
    connect(m_releaseCheck, &ReleaseCheck::upToDate, this, [this]()
    {
        if (m_updateAsked)
            {
                QMessageBox::information(this, tr("Check for updates"),
                                         tr("This is the latest version, %1.").arg(QApplication::applicationVersion()));
            }
    });
    connect(m_releaseCheck, &ReleaseCheck::failed, this, [this](const QString &why)
    {
        qWarning() << "update check:" << why;
        if (m_updateAsked)
            {
                QMessageBox::warning(this, tr("Check for updates"), tr("Could not find out about newer versions: %1").arg(why));
            }
    });
    m_updateLabel = new QLabel(this);
    m_updateLabel->setTextFormat(Qt::RichText);
    m_updateLabel->setToolTip(tr("What is new, and how to get it"));
    connect(m_updateLabel, &QLabel::linkActivated, this, &MainWindow::showNewRelease);
    ui->statusBar->addPermanentWidget(m_updateLabel);

    // once a day, a while after the start: the window first
    const QSettings s;
    const QDateTime lastCheck = s.value(kLastUpdateCheck).toDateTime();
    if (!ReleaseCheck::currentTag().isEmpty() && s.value(kCheckForUpdates, true).toBool()
            && (!lastCheck.isValid() || lastCheck.secsTo(QDateTime::currentDateTime()) > 20 * 3600))
        {
            QTimer::singleShot(8000, this, [this]() { checkForUpdates(false); });
        }
}

void MainWindow::setUpdateShown(bool shown)
{
    m_updateAction->setVisible(shown);
    ui->statusBar->setVisible(shown);
}

void MainWindow::showAbout()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("About"));
    box.setIconPixmap(QPixmap(":/images/qtjsondiff.png").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    box.setTextFormat(Qt::RichText);
    box.setTextInteractionFlags(Qt::TextBrowserInteraction);
    box.setText("<b>" + qApp->property("appname").toString() + " " + qApp->property("appversion").toString() + "</b><br><br>"
                + tr("Viewer and diff of JSON: files, URLs or pasted text.") + "<br><br>"
                + tr("Creator: ") + "Yuriy Kuzin<br>"
                + tr("Compiled with Qt: ") + QT_VERSION_STR + "<br>"
                + tr("Runtime Qt: ") + qVersion() + "<br>"
                + (ReleaseCheck::currentTag().isEmpty() ? QString() : tr("Release: ") + ReleaseCheck::currentTag() + "<br>")
                + tr("Project sources: ") + QString("<a href=\"%1\">%1</a><br><br>").arg(QLatin1String(kRepository))
                + "<img src=\":/images/flag-ukraine.png\" width=\"24\" height=\"16\"> "
                + tr("<a href=\"%1\">Support Ukraine</a> in its fight for independence against the empire.")
                .arg(QLatin1String(kSupportUkraine)));
    box.exec();
}

void MainWindow::checkForUpdates(bool asked)
{
    if (ReleaseCheck::currentTag().isEmpty())
        {
            if (asked)
                {
                    QMessageBox::information(this, tr("Check for updates"),
                                             tr("This copy was not built for a release (it is a development build or a "
                                                "distribution's package), so it cannot tell how new it is. The releases are "
                                                "<a href=\"%1\">here</a>.").arg(ReleaseCheck::releasesPage().toString()));
                }
            return;
        }
    // the daily check running when the user asks: its answer is shown; the user's stays shown when the daily one comes
    m_updateAsked = asked || (m_updateAsked && m_releaseCheck->isChecking());
    QSettings().setValue(kLastUpdateCheck, QDateTime::currentDateTime());
    m_releaseCheck->check();
}

void MainWindow::showNewRelease()
{
    if (!m_newRelease.isValid())
        {
            return;
        }
    const ReleaseCheck::Release release = m_newRelease;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Version %1").arg(release.version));
    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    QVersionNumber ours;
    QString ourBuild;
    ReleaseCheck::parseTag(ReleaseCheck::currentTag(), &ours, &ourBuild);
    const auto day = [](const QString &built) { return QDateTime::fromString(built, "yyyyMMddHHmm").date(); };
    QLabel *intro = new QLabel(tr("Version %1 of %2 is out, made on %3. This one is %4, of %5.")
                               .arg(release.version, qApp->property("appname").toString(),
                                    QLocale().toString(day(release.built), QLocale::ShortFormat), ours.toString(),
                                    QLocale().toString(day(ourBuild), QLocale::ShortFormat)), &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    QTextBrowser *notes = new QTextBrowser(&dialog);
    notes->setOpenExternalLinks(true);
    notes->setMarkdown(release.notes.isEmpty() ? tr("No notes came with it.") : release.notes);
    layout->addWidget(notes, 1);
    QDialogButtonBox *buttons = new QDialogButtonBox(&dialog);
    // an AppImage and an installed copy replace themselves; the others are pointed to the page
    const bool updatesItself = Updater::assetFor(release) != nullptr;
    if (updatesItself)
        {
            QPushButton *update = buttons->addButton(tr("Update now"), QDialogButtonBox::AcceptRole);
            update->setIcon(Icons::named("go-next"));
            update->setDefault(true);
            connect(update, &QPushButton::clicked, &dialog, [this, &dialog, release]()
            {
                dialog.accept();
                updateTo(release);
            });
        }
    QPushButton *page = buttons->addButton(tr("Open the release page"), QDialogButtonBox::AcceptRole);
    if (!updatesItself)
        {
            page->setIcon(Icons::named("go-next"));
        }
    QPushButton *skip = buttons->addButton(tr("Skip this version"), QDialogButtonBox::DestructiveRole);
    buttons->addButton(tr("Later"), QDialogButtonBox::RejectRole);
    connect(page, &QPushButton::clicked, &dialog, [&dialog, release]()
    {
        QDesktopServices::openUrl(release.page.isValid() ? release.page : ReleaseCheck::releasesPage());
        dialog.accept();
    });
    connect(skip, &QPushButton::clicked, &dialog, [this, &dialog, release]()
    {
        // not shown again until a newer one comes
        QSettings().setValue(kSkippedRelease, release.tag);
        setUpdateShown(false);
        dialog.reject();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(560, 440);
    dialog.exec();
}

void MainWindow::updateTo(const ReleaseCheck::Release &release)
{
    const Updater::Next next = Updater::prepare(this, release);
    if (!next.isValid())
        {
            return;
        }
    if (Updater::kind() == Updater::Kind::AppImage)
        {
            setUpdateShown(false);
            if (QMessageBox::question(this, tr("Update"), tr("Version %1 is in place. Restart now to use it?").arg(release.version))
                    != QMessageBox::Yes)
                {
                    return;
                }
        }
    // the installer waits for the program to end; the window stays if the new version does not start
    if (!QProcess::startDetached(next.program, next.arguments))
        {
            QMessageBox::warning(this, tr("Update"), tr("Could not start %1. Start it by hand, or take the new version "
                                                        "from the release page.").arg(QDir::toNativeSeparators(next.program)));
            return;
        }
    close();
}
