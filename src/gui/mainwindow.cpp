/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "mainwindow.h"

#include <QtProcessorDetection>
#include <QtSystemDetection>

#include <algorithm>
#include <chrono>
#include <utility>

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDebug>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QMimeData>
#include <QOverload>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QString>
#include <QTimer>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <QCryptographicHash>
#include <QScopeGuard>
#endif

#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/global.h"
#include "base/net/downloadmanager.h"
#include "base/path.h"
#include "base/plugins/pluginsengine.h"
#include "base/preferences.h"
#include "base/search/searchpluginmanager.h"
#include "base/rss/rss_folder.h"
#include "base/rss/rss_session.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "base/utils/password.h"
#include "base/version.h"
#include "aboutdialog.h"
#include "autoexpandabledialog.h"
#include "connectionpopover.h"
#include "cookiesdialog.h"
#include "design/designicons.h"
#include "design/designtokens.h"
#include "design/emptystate.h"
#include "design/droptarget.h"
#include "design/feedback.h"
#include "design/logowindows.h"
#include "design/navigationsidebar.h"
#include "design/pageheader.h"
#include "design/pageview.h"
#include "design/panels.h"
#include "desktopintegration.h"
#include "downloadfromurldialog.h"
#include "executionlogwidget.h"
#include "log/problemswidget.h"
#include "interfaces/iguiapplication.h"
#include "lineedit.h"
#include "optionsdialog.h"
#include "powermanagement/powermanagement.h"
#include "properties/peerlistwidget.h"
#include "properties/propertieswidget.h"
#include "properties/proptabbar.h"
#include "rss/rsswidget.h"
#include "search/searchpluginselectdialog.h"
#include "search/searchwidget.h"
#include "speedlimitdialog.h"
#include "statsdialog.h"
#include "statusbar.h"
#include "torrentcreatordialog.h"
#include "trackerlist/trackerlistwidget.h"
#include "transferlistfilterswidget.h"
#include "transferlistmodel.h"
#include "transferlistwidget.h"
#include "ui_mainwindow.h"
#include "uithememanager.h"
#include "utils.h"
#include "utils/keysequence.h"

#ifdef ENABLE_PLUGINS
#include "plugins/pluginsdialog.h"
#endif

#ifdef Q_OS_MACOS
#include "macosdockbadge/badger.h"
#include "macosstatusitem/statusitem.h"
#include "macutilities.h"
#endif
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
#include "programupdater.h"
#endif

using namespace std::chrono_literals;

namespace
{
#define SETTINGS_KEY(name) u"GUI/" name
#define EXECUTIONLOG_SETTINGS_KEY(name) (SETTINGS_KEY(u"Log/"_s) name)

    const std::chrono::seconds PREVENT_SUSPEND_INTERVAL {60};

    // Below these widths the panels lie over the list
    const int FLOATING_DETAILS_WIDTH = 1100;
    const int FLOATING_SIDEBAR_WIDTH = 760;
    const QSize MINIMUM_WINDOW_SIZE {640, 480};
    const int SIDEBAR_WIDTH_MIN = 200;
    const int SIDEBAR_WIDTH_MAX = 400;
    const int DETAILS_WIDTH_MIN = 320;
    const int DETAILS_HEIGHT_MIN = 180;
    const int DETAILS_HEIGHT = 280;
    const int LIST_WIDTH_MIN = 360;
    const int LIST_HEIGHT_MIN = 140;
    const int CONTENT_MARGIN = 8;
    const int PANEL_SLIDE_DISTANCE = 8;

#if defined(Q_OS_WIN)
#if defined(Q_PROCESSOR_X86_64)
    const QString PYTHON_INSTALLER_URL = u"https://www.python.org/ftp/python/3.14.5/python-3.14.5-amd64.exe"_s;
    const QByteArray PYTHON_INSTALLER_SHA2_256 = QByteArrayLiteral("f9c09f5ed6f796fd1a8bc5ddfa41715a494b453c4781f0e35d5077cf9fa58f6d");
#elif defined(Q_PROCESSOR_ARM_64)
    const QString PYTHON_INSTALLER_URL = u"https://www.python.org/ftp/python/3.14.5/python-3.14.5-arm64.exe"_s;
    const QByteArray PYTHON_INSTALLER_SHA2_256 = QByteArrayLiteral("f4a7df6ab4fa375cd7296127ff6b9a14fbd1313f51864ce020185deba10144fa");
#endif
#endif // Q_OS_WIN
}

MainWindow::MainWindow(IGUIApplication *app, const WindowState initialState, const QString &titleSuffix)
    : GUIApplicationComponent(app)
    , m_ui {new Ui::MainWindow}
    , m_downloadRate {Utils::Misc::friendlyUnit(0, true)}
    , m_uploadRate {Utils::Misc::friendlyUnit(0, true)}
    , m_pwr {new PowerManagement}
    , m_preventTimer {new QTimer(this)}
    , m_storeExecutionLogEnabled {EXECUTIONLOG_SETTINGS_KEY(u"Enabled"_s)}
    , m_storeDownloadTrackerFavicon {SETTINGS_KEY(u"DownloadTrackerFavicon"_s)}
    , m_storeSearchPageShown {SETTINGS_KEY(u"MainWindow/SearchPageShown"_s)}
    , m_storeRSSPageShown {SETTINGS_KEY(u"MainWindow/RSSPageShown"_s)}
    , m_storeDetailsAtBottom {SETTINGS_KEY(u"MainWindow/DetailsAtBottom"_s)}
    , m_storeDetailsWidth {SETTINGS_KEY(u"MainWindow/DetailsWidth"_s)}
    , m_storeDetailsHeight {SETTINGS_KEY(u"MainWindow/DetailsHeight"_s)}
    , m_storeExecutionLogTypes {EXECUTIONLOG_SETTINGS_KEY(u"Types"_s), Log::MsgType::ALL}
#ifdef Q_OS_MACOS
    , m_badger {std::make_unique<MacUtils::Badger>()}
    , m_statusItem {std::make_unique<MacUtils::StatusItem>()}
#endif // Q_OS_MACOS
{
    m_ui->setupUi(this);
    setMinimumSize(MINIMUM_WINDOW_SIZE);

    Preferences *const pref = Preferences::instance();
    m_uiLocked = pref->isUILocked();
    m_displaySpeedInTitle = pref->speedInTitleBar();
#ifdef Q_OS_MACOS
    m_statusItem->setVisible(pref->isMacOSMenuBarIconEnabled());
#else
    // Setting icons
    setWindowIcon(UIThemeManager::instance()->getIcon(u"qbittorrent"_s));
#endif // Q_OS_MACOS

    setTitleSuffix(titleSuffix);

    m_ui->actionOpen->setIcon(UIThemeManager::instance()->getIcon(u"list-add"_s));
    m_ui->actionDownloadFromURL->setIcon(UIThemeManager::instance()->getIcon(u"insert-link"_s));
    m_ui->actionSetGlobalSpeedLimits->setIcon(UIThemeManager::instance()->getIcon(u"speedometer"_s));
    m_ui->actionCreateTorrent->setIcon(UIThemeManager::instance()->getIcon(u"torrent-creator"_s, u"document-edit"_s));
    m_ui->actionAbout->setIcon(UIThemeManager::instance()->getIcon(u"help-about"_s));
    m_ui->actionStatistics->setIcon(UIThemeManager::instance()->getIcon(u"view-statistics"_s));
    m_ui->actionTopQueuePos->setIcon(UIThemeManager::instance()->getIcon(u"go-top"_s));
    m_ui->actionIncreaseQueuePos->setIcon(UIThemeManager::instance()->getIcon(u"go-up"_s));
    m_ui->actionDecreaseQueuePos->setIcon(UIThemeManager::instance()->getIcon(u"go-down"_s));
    m_ui->actionBottomQueuePos->setIcon(UIThemeManager::instance()->getIcon(u"go-bottom"_s));
    m_ui->actionDelete->setIcon(UIThemeManager::instance()->getIcon(u"list-remove"_s));
    m_ui->actionDocumentation->setIcon(UIThemeManager::instance()->getIcon(u"help-contents"_s));
    m_ui->actionDonateMoney->setIcon(UIThemeManager::instance()->getIcon(u"wallet-open"_s));
    m_ui->actionExit->setIcon(UIThemeManager::instance()->getIcon(u"application-exit"_s));
    m_ui->actionLock->setIcon(UIThemeManager::instance()->getIcon(u"object-locked"_s));
    m_ui->actionOptions->setIcon(UIThemeManager::instance()->getIcon(u"configure"_s, u"preferences-system"_s));
    m_ui->actionStart->setIcon(UIThemeManager::instance()->getIcon(u"torrent-start"_s, u"media-playback-start"_s));
    m_ui->actionStop->setIcon(UIThemeManager::instance()->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s));
    m_ui->actionPauseSession->setIcon(UIThemeManager::instance()->getIcon(u"pause-session"_s, u"media-playback-pause"_s));
    m_ui->actionResumeSession->setIcon(UIThemeManager::instance()->getIcon(u"torrent-start"_s, u"media-playback-start"_s));
    m_ui->menuAutoShutdownOnDownloadsCompletion->setIcon(UIThemeManager::instance()->getIcon(u"task-complete"_s, u"application-exit"_s));
    m_ui->actionManageCookies->setIcon(UIThemeManager::instance()->getIcon(u"browser-cookies"_s, u"preferences-web-browser-cookies"_s));
    m_ui->actionManagePlugins->setIcon(UIThemeManager::instance()->getIcon(u"plugins"_s));
    m_ui->menuLog->setIcon(UIThemeManager::instance()->getIcon(u"help-contents"_s));
    m_ui->actionCheckForUpdates->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
    m_ui->actionOpenDestinationFolder->setIcon(UIThemeManager::instance()->getIcon(u"directory"_s, u"folder"_s));

    m_ui->actionPauseSession->setVisible(!BitTorrent::Session::instance()->isPaused());
    m_ui->actionResumeSession->setVisible(BitTorrent::Session::instance()->isPaused());
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::paused, this, [this]
    {
        m_ui->actionPauseSession->setVisible(false);
        m_ui->actionResumeSession->setVisible(true);
        refreshWindowTitle();
        refreshTrayIconTooltip();
    });
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::resumed, this, [this]
    {
        m_ui->actionPauseSession->setVisible(true);
        m_ui->actionResumeSession->setVisible(false);
        refreshWindowTitle();
        refreshTrayIconTooltip();
    });

    // These rare actions have their own menu, so one click on "Lock" is enough
    auto *lockMenu = new QMenu(tr("UI lock password"), m_ui->menuView);
    lockMenu->addAction(tr("&Set Password"), this, &MainWindow::defineUILockPassword);
    lockMenu->addAction(tr("&Clear Password"), this, &MainWindow::clearUILockPassword);
    m_ui->menuView->insertMenu(m_ui->actionLock, lockMenu);

    updateAltSpeedsBtn(BitTorrent::Session::instance()->isAltGlobalSpeedLimitEnabled());

    connect(BitTorrent::Session::instance(), &BitTorrent::Session::speedLimitModeChanged, this, &MainWindow::updateAltSpeedsBtn);

    m_ui->centralWidgetLayout->setContentsMargins(0, 0, 0, 0);
    m_ui->centralWidgetLayout->setSpacing(0);

    m_pages = new QStackedWidget(this);
    createHeader();
    createTransfersPage();
    createSidebar();

    m_statusBar = new StatusBar;
    connect(m_statusBar.data(), &StatusBar::alternativeSpeedsButtonClicked, this, &MainWindow::toggleAlternativeSpeeds);

    auto *contentPanel = new ContentPanel;
    auto *contentLayout = new QVBoxLayout(contentPanel);
    contentLayout->setContentsMargins(1, 1, 1, 1);
    contentLayout->setSpacing(0);
    contentLayout->addWidget(m_header);
    contentLayout->addWidget(m_pages, 1);
    contentLayout->addWidget(m_statusBar);

    m_dropTarget = new DropTarget(contentPanel);
    connect(m_dropTarget, &DropTarget::torrentsDropped, this, [this](const QStringList &sources) { this->app()->addTorrentManager()->addTorrents(sources); });
    connect(m_dropTarget, &DropTarget::contentDropped, this, &MainWindow::createTorrentTriggered);
    setAcceptDrops(true);

    // Lies over the page, so it is above the other widgets of the panel
    createFilterOptions();

    m_contentArea = new QWidget;
    auto *contentAreaLayout = new QHBoxLayout(m_contentArea);
    contentAreaLayout->setContentsMargins(0, 0, CONTENT_MARGIN, CONTENT_MARGIN);
    contentAreaLayout->addWidget(contentPanel);

    m_splitter = new QSplitter(Qt::Horizontal, m_ui->centralWidget);
    m_splitter->setProperty("plain", true);
    m_splitter->setHandleWidth(1);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_sidebar);
    m_splitter->addWidget(m_contentArea);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_ui->centralWidgetLayout->addWidget(m_splitter);
    connect(m_splitter, &QSplitter::splitterMoved, this, &MainWindow::saveSplitterSettings);

    const int savedSidebarWidth = pref->getFiltersSidebarWidth();
    const int sidebarWidth = (savedSidebarWidth < SIDEBAR_WIDTH_MIN) ? Design::Size::SIDEBAR : qMin(savedSidebarWidth, SIDEBAR_WIDTH_MAX);
    m_splitter->setSizes({sidebarWidth, (width() - sidebarWidth)});

    connect(m_pages, &QStackedWidget::currentChanged, this, &MainWindow::handlePageChanged);

    m_queueSeparatorMenu = m_ui->menuEdit->insertSeparator(m_ui->actionTopQueuePos);
    m_ui->menuEdit->insertAction(m_ui->actionDelete, m_ui->actionOpenDestinationFolder);
    m_ui->menuOptions->insertAction(m_ui->menuAutoShutdownOnDownloadsCompletion->menuAction(), m_ui->actionSetGlobalSpeedLimits);

    // Transfer list slots
    connect(m_ui->actionStart, &QAction::triggered, m_transferListWidget, &TransferListWidget::startSelectedTorrents);
    connect(m_ui->actionStop, &QAction::triggered, m_transferListWidget, &TransferListWidget::stopSelectedTorrents);
    connect(m_ui->actionPauseSession, &QAction::triggered, m_transferListWidget, &TransferListWidget::pauseSession);
    connect(m_ui->actionResumeSession, &QAction::triggered, m_transferListWidget, &TransferListWidget::resumeSession);
    connect(m_ui->actionOpenDestinationFolder, &QAction::triggered, m_transferListWidget, &TransferListWidget::openSelectedTorrentsFolder);
    connect(m_ui->actionDelete, &QAction::triggered, m_transferListWidget, &TransferListWidget::softDeleteSelectedTorrents);
    connect(m_ui->actionTopQueuePos, &QAction::triggered, m_transferListWidget, &TransferListWidget::topQueuePosSelectedTorrents);
    connect(m_ui->actionIncreaseQueuePos, &QAction::triggered, m_transferListWidget, &TransferListWidget::increaseQueuePosSelectedTorrents);
    connect(m_ui->actionDecreaseQueuePos, &QAction::triggered, m_transferListWidget, &TransferListWidget::decreaseQueuePosSelectedTorrents);
    connect(m_ui->actionBottomQueuePos, &QAction::triggered, m_transferListWidget, &TransferListWidget::bottomQueuePosSelectedTorrents);
    connect(m_ui->actionMinimize, &QAction::triggered, this, &MainWindow::minimizeWindow);
    connect(m_ui->actionUseAlternativeSpeedLimits, &QAction::triggered, this, &MainWindow::toggleAlternativeSpeeds);

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    connect(m_ui->actionCheckForUpdates, &QAction::triggered, this, [this]() { checkProgramUpdate(true); });

    // trigger an early check on startup
    if (pref->isUpdateCheckEnabled())
        checkProgramUpdate(false);
#else
    m_ui->actionCheckForUpdates->setVisible(false);
#endif

    // Certain menu items should reside at specific places on macOS.
    // Qt partially does it on its own, but updates and different languages require tuning.
    m_ui->actionExit->setMenuRole(QAction::QuitRole);
    m_ui->actionAbout->setMenuRole(QAction::AboutRole);
    m_ui->actionCheckForUpdates->setMenuRole(QAction::ApplicationSpecificRole);
    m_ui->actionOptions->setMenuRole(QAction::PreferencesRole);

#ifdef Q_OS_MACOS
    // Set up native macOS menus
    MacUtils::setupFileMenu(m_ui->menuFile);

    auto *windowMenu = new QMenu(tr("&Window"), this);
    m_ui->menubar->insertMenu(m_ui->menuHelp->menuAction(), windowMenu);
    MacUtils::setupWindowMenu(windowMenu);
#endif

    connect(m_ui->actionManageCookies, &QAction::triggered, this, &MainWindow::manageCookies);

#ifdef ENABLE_PLUGINS
    connect(m_ui->actionManagePlugins, &QAction::triggered, this, &MainWindow::managePlugins);
#else
    m_ui->menuPlugins->hide();
#endif

    // Initialise system sleep inhibition timer
    m_preventTimer->setSingleShot(true);
    connect(m_preventTimer, &QTimer::timeout, this, &MainWindow::updatePowerManagementState);
    connect(pref, &Preferences::changed, this, &MainWindow::updatePowerManagementState);
    updatePowerManagementState();

    // Configure BT session according to options
    loadPreferences();

    connect(BitTorrent::Session::instance(), &BitTorrent::Session::statsUpdated, this, &MainWindow::loadSessionStats);
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::torrentsUpdated, this, &MainWindow::reloadTorrentStats);

    createKeyboardShortcuts();

#ifndef Q_OS_MACOS
    createAppMenu();
#endif

    // View settings
    m_ui->actionShowStatusbar->setChecked(pref->isStatusbarDisplayed());
    m_ui->actionSpeedInTitleBar->setChecked(pref->speedInTitleBar());
    m_ui->actionRSSReader->setChecked(m_storeRSSPageShown.get(true));
    m_ui->actionSearchWidget->setChecked(m_storeSearchPageShown.get(true));
    m_ui->actionExecutionLogs->setChecked(isExecutionLogEnabled());

    const Log::MsgTypes flags = executionLogMsgTypes();
    m_ui->actionNormalMessages->setChecked(flags.testFlag(Log::NORMAL));
    m_ui->actionInformationMessages->setChecked(flags.testFlag(Log::INFO));
    m_ui->actionWarningMessages->setChecked(flags.testFlag(Log::WARNING));
    m_ui->actionCriticalMessages->setChecked(flags.testFlag(Log::CRITICAL));

    on_actionExecutionLogs_triggered(m_ui->actionExecutionLogs->isChecked());
    on_actionNormalMessages_triggered(m_ui->actionNormalMessages->isChecked());
    on_actionInformationMessages_triggered(m_ui->actionInformationMessages->isChecked());
    on_actionWarningMessages_triggered(m_ui->actionWarningMessages->isChecked());
    on_actionCriticalMessages_triggered(m_ui->actionCriticalMessages->isChecked());
    updateNavigation();
    // Auto shutdown actions
    auto *autoShutdownGroup = new QActionGroup(this);
    autoShutdownGroup->setExclusive(true);
    autoShutdownGroup->addAction(m_ui->actionAutoShutdownDisabled);
    autoShutdownGroup->addAction(m_ui->actionAutoExit);
    autoShutdownGroup->addAction(m_ui->actionAutoShutdown);
    autoShutdownGroup->addAction(m_ui->actionAutoSuspend);
    autoShutdownGroup->addAction(m_ui->actionAutoHibernate);
    autoShutdownGroup->addAction(m_ui->actionAutoReboot);
#if (!defined(Q_OS_UNIX) || defined(Q_OS_MACOS)) || defined(QBT_USES_DBUS)
    m_ui->actionAutoShutdown->setChecked(pref->shutdownWhenDownloadsComplete());
    m_ui->actionAutoReboot->setChecked(pref->rebootWhenDownloadsComplete());
    m_ui->actionAutoSuspend->setChecked(pref->suspendWhenDownloadsComplete());
    m_ui->actionAutoHibernate->setChecked(pref->hibernateWhenDownloadsComplete());
#ifdef Q_OS_MACOS
    // macOS doesn't support Hibernate via Apple Events API
    m_ui->actionAutoHibernate->setDisabled(true);
#endif
#else
    m_ui->actionAutoShutdown->setDisabled(true);
    m_ui->actionAutoSuspend->setDisabled(true);
    m_ui->actionAutoHibernate->setDisabled(true);
#endif
    m_ui->actionAutoExit->setChecked(pref->shutdownqBTWhenDownloadsComplete());

    if (!autoShutdownGroup->checkedAction())
        m_ui->actionAutoShutdownDisabled->setChecked(true);

    // Load Window state and sizes
    loadSettings();

    populateDesktopIntegrationMenu();
#ifndef Q_OS_MACOS
    connect(app->desktopIntegration()->menu(), &QMenu::aboutToShow, this, [this]()
    {
        m_ui->actionToggleVisibility->setText(isVisible() ? tr("Hide") : tr("Show"));
    });
    connect(m_ui->actionToggleVisibility, &QAction::triggered, this, &MainWindow::toggleVisibility);
    m_ui->actionLock->setVisible(app->desktopIntegration()->isActive());
    connect(app->desktopIntegration(), &DesktopIntegration::stateChanged, this, [this, app]()
    {
        m_ui->actionLock->setVisible(app->desktopIntegration()->isActive());
    });
#endif
    connect(app->desktopIntegration(), &DesktopIntegration::notificationClicked, this, &MainWindow::desktopNotificationClicked);
    connect(app->desktopIntegration(), &DesktopIntegration::activationRequested, this, [this]()
    {
#ifdef Q_OS_MACOS
        if (!isVisible())
            activate();
#else
        toggleVisibility();
#endif
    });

#ifdef Q_OS_MACOS
    if (initialState == WindowState::Normal)
    {
        show();
        activateWindow();
        raise();
    }
    else
    {
        // Make sure the Window is visible if we don't have a tray icon
        showMinimized();
    }
#else
    if (app->desktopIntegration()->isActive())
    {
        if ((initialState == WindowState::Normal) && !m_uiLocked)
        {
            show();
            activateWindow();
            raise();
        }
        else if (initialState == WindowState::Minimized)
        {
            showMinimized();
            if (pref->minimizeToTray())
            {
                hide();
                if (!pref->minimizeToTrayNotified())
                {
                    app->desktopIntegration()->showNotification(tr("qBittorrent is minimized to tray"), tr("This behavior can be changed in the settings. You won't be reminded again."));
                    pref->setMinimizeToTrayNotified(true);
                }
            }
        }
    }
    else
    {
        // Make sure the Window is visible if we don't have a tray icon
        if (initialState != WindowState::Normal)
        {
            showMinimized();
        }
        else
        {
            show();
            activateWindow();
            raise();
        }
    }
#endif

    m_ui->actionShowFiltersSidebar->setChecked(pref->isFiltersSidebarVisible());
    updateLayoutMode();

    // Start watching the executable for updates
    m_executableWatcher = new QFileSystemWatcher(this);
    connect(m_executableWatcher, &QFileSystemWatcher::fileChanged, this, &MainWindow::notifyOfUpdate);
    m_executableWatcher->addPath(qApp->applicationFilePath());

    m_transferListWidget->setFocus();

    updateTransfersPage();
    handlePageChanged();
    connect(m_transferListWidget->getSourceModel(), &QAbstractItemModel::rowsInserted, this, &MainWindow::updateTransfersPage);
    connect(m_transferListWidget->getSourceModel(), &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateTransfersPage);
    connect(m_transferListWidget, &TransferListWidget::visibleTorrentsCountChanged, this, &MainWindow::updateTransfersPage);

    updateConnectionStatus();
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::statsUpdated, this, &MainWindow::updateConnectionStatus);

    qApp->installEventFilter(this);

    connect(pref, &Preferences::changed, this, &MainWindow::optionsSaved);

#ifdef ENABLE_PLUGINS
    populatePluginsMenu();
#endif

    qDebug("GUI Built");
}

MainWindow::~MainWindow()
{
    delete m_ui;
}

bool MainWindow::isExecutionLogEnabled() const
{
    return m_storeExecutionLogEnabled.get(true);
}

void MainWindow::setExecutionLogEnabled(const bool value)
{
    m_storeExecutionLogEnabled = value;
}

Log::MsgTypes MainWindow::executionLogMsgTypes() const
{
    return m_storeExecutionLogTypes;
}

void MainWindow::setExecutionLogMsgTypes(const Log::MsgTypes value)
{
    m_executionLog->setMessageTypes(value);
    m_storeExecutionLogTypes = value;
}

bool MainWindow::isDownloadTrackerFavicon() const
{
    return m_storeDownloadTrackerFavicon;
}

void MainWindow::setDownloadTrackerFavicon(const bool value)
{
    if (m_transferListFiltersWidget)
        m_transferListFiltersWidget->setDownloadTrackerFavicon(value);
    m_storeDownloadTrackerFavicon = value;
}

void MainWindow::setTitleSuffix(const QString &suffix)
{
    const auto emDash = QChar(0x2014);
    const QString separator = u' ' + emDash + u' ';
    m_windowTitle = QStringLiteral("qBittorrent " QBT_VERSION)
        + (!suffix.isEmpty() ? (separator + suffix) : QString());

    refreshWindowTitle();
}

void MainWindow::createHeader()
{
    m_header = new PageHeader;
    m_columnFilterEdit = m_header->filterEdit();
    m_columnFilterEdit->setPlaceholderText(tr("Filter torrents..."));
    m_columnFilterEdit->setAccessibleName(tr("Filter torrents..."));
    m_columnFilterEdit->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_columnFilterEdit, &QWidget::customContextMenuRequested, this, &MainWindow::showFilterContextMenu);
    connect(m_columnFilterEdit, &LineEdit::textUpdated, this, &MainWindow::applyTransferListFilter);

    connect(m_header, &PageHeader::backRequested, this, [this]
    {
        if (m_options && (m_pages->currentWidget() == m_options))
            closeOptions();
        else if (m_rssWidget)
            m_rssWidget->goBack();
    });
    connect(m_header, &PageHeader::sidebarRequested, this, [this]
    {
        if (m_isNarrow)
        {
            openFloatingSidebar();
        }
        else
        {
            m_ui->actionShowFiltersSidebar->setChecked(true);
            showFiltersSidebar(true);
        }
    });
    connect(m_header->displayButton(), &QPushButton::clicked, this, &MainWindow::showDisplayMenu);
    connect(m_header->detailsButton(), &QPushButton::clicked, this, &MainWindow::setDetailsShown);
    connect(m_header->addButton(), &QPushButton::clicked, this, &MainWindow::on_actionDownloadFromURL_triggered);
}

void MainWindow::createTransfersPage()
{
    m_transferListWidget = new TransferListWidget(app(), this);
    m_transferListWidget->setAccessibleName(tr("Transfers"));

    m_noTorrentsState = new EmptyState(u"download"_s);
    m_noTorrentsState->setTitle(tr("Add your first torrent"));
    m_noTorrentsState->setText(tr("Add a torrent file or a magnet link. You can also drop it anywhere in this window."));
    connect(m_noTorrentsState->addButton(u"plus"_s, tr("Add torrent"), true), &QPushButton::clicked, this, &MainWindow::on_actionDownloadFromURL_triggered);

    m_nothingFoundState = new EmptyState(u"search"_s);
    m_clearFilterButton = m_nothingFoundState->addButton({}, tr("Clear filter"));
    connect(m_clearFilterButton, &QPushButton::clicked, m_columnFilterEdit, &QLineEdit::clear);

    m_listStack = new QStackedWidget;
    m_listStack->setContentsMargins(CONTENT_MARGIN, 0, CONTENT_MARGIN, 0);
    m_listStack->setMinimumSize(LIST_WIDTH_MIN, LIST_HEIGHT_MIN);
    m_listStack->addWidget(m_transferListWidget);
    m_listStack->addWidget(m_noTorrentsState);
    m_listStack->addWidget(m_nothingFoundState);

    m_detailsPanel = new SidePanel;
    m_detailsPanel->setMinimumSize(DETAILS_WIDTH_MIN, DETAILS_HEIGHT_MIN);
    m_propertiesWidget = new PropertiesWidget(m_detailsPanel);
    auto *detailsLayout = new QVBoxLayout(m_detailsPanel);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    detailsLayout->addWidget(m_propertiesWidget);

    connect(m_transferListWidget, &TransferListWidget::currentTorrentChanged, m_propertiesWidget, &PropertiesWidget::loadTorrentInfos);
    connect(m_transferListWidget, &TransferListWidget::detailsRequested, this, [this] { setDetailsShown(true); });
    connect(m_transferListWidget, &TransferListWidget::selectionCountChanged, this, [this](const int count)
    {
        m_header->setSelectionCount(count);
        updateDetailsPanel();
    });
    connect(m_header, &PageHeader::selectionCleared, m_transferListWidget, [this]
    {
        m_transferListWidget->clearSelection();
        m_transferListWidget->setFocus();
    });
    connect(m_propertiesWidget, &PropertiesWidget::closeRequested, this, [this] { setDetailsShown(false); });
    connect(m_propertiesWidget, &PropertiesWidget::moreActionsRequested, m_transferListWidget, &TransferListWidget::popupListMenu);
    connect(m_propertiesWidget, &PropertiesWidget::editTrackersRequested, m_transferListWidget, &TransferListWidget::editTorrentTrackers);
    connect(m_propertiesWidget, &PropertiesWidget::setLocationRequested, m_transferListWidget, &TransferListWidget::setSelectedTorrentsLocation);
    connect(m_propertiesWidget, &PropertiesWidget::openAdvancedSettingsLinkActivated, this, [this]
    {
        on_actionOptions_triggered();
        m_options->showSpeedWidgetSetting();
    });

    const auto *closeDetailsShortcut = new QShortcut(Qt::Key_Escape, m_detailsPanel, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(closeDetailsShortcut, &QShortcut::activated, this, [this]
    {
        setDetailsShown(false);
        m_transferListWidget->setFocus();
    });

    m_transfersSplitter = new QSplitter(m_storeDetailsAtBottom.get(false) ? Qt::Vertical : Qt::Horizontal);
    m_transfersSplitter->setHandleWidth(1);
    m_transfersSplitter->setChildrenCollapsible(false);
    m_transfersSplitter->addWidget(m_listStack);
    m_transfersSplitter->addWidget(m_detailsPanel);
    m_transfersSplitter->setStretchFactor(0, 1);
    m_transfersSplitter->setStretchFactor(1, 0);
    connect(m_transfersSplitter, &QSplitter::splitterMoved, this, [this]
    {
        const int size = m_transfersSplitter->sizes().value(1);
        if (size <= 0)
            return;
        if (m_storeDetailsAtBottom.get(false))
            m_storeDetailsHeight = size;
        else
            m_storeDetailsWidth = size;
    });

    m_transfersPage = new QWidget;
    auto *pageLayout = new QVBoxLayout(m_transfersPage);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(m_transfersSplitter);
    m_transfersPage->installEventFilter(this);
    m_pages->addWidget(m_transfersPage);

    // The bar for several selected torrents
    connect(m_header->addSelectionButton(u"play"_s, tr("Start")), &QPushButton::clicked, m_transferListWidget, &TransferListWidget::startSelectedTorrents);
    connect(m_header->addSelectionButton(u"stop"_s, tr("Stop")), &QPushButton::clicked, m_transferListWidget, &TransferListWidget::stopSelectedTorrents);
    const auto addMenuButton = [this](const QString &iconName, const QString &text, void (TransferListWidget::*fillMenu)(QMenu *))
    {
        QPushButton *button = m_header->addSelectionButton(iconName, text);
        connect(button, &QPushButton::clicked, this, [this, button, fillMenu]
        {
            auto *menu = new QMenu(this);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            (m_transferListWidget->*fillMenu)(menu);
            menu->popup(button->mapToGlobal(QPoint(0, (button->height() + 4))));
        });
    };
    addMenuButton(u"folder"_s, tr("Category"), &TransferListWidget::fillCategoryMenu);
    addMenuButton(u"tag"_s, tr("Tags"), &TransferListWidget::fillTagsMenu);
    connect(m_header->addSelectionButton(u"trash"_s, tr("Remove")), &QPushButton::clicked, m_transferListWidget, &TransferListWidget::softDeleteSelectedTorrents);
    QPushButton *moreButton = m_header->addSelectionButton(u"more"_s, {});
    moreButton->setAccessibleName(tr("More"));
    moreButton->setToolTip(tr("More"));
    moreButton->setFixedWidth(Design::Size::CONTROL);
    connect(moreButton, &QPushButton::clicked, this, [this, moreButton]
    {
        m_transferListWidget->popupListMenu(moreButton->mapToGlobal(QPoint(0, (moreButton->height() + 4))));
    });
}

void MainWindow::createSidebar()
{
    m_sidebar = new NavigationSidebar;
    m_sidebar->setMinimumWidth(SIDEBAR_WIDTH_MIN);
    m_sidebar->setMaximumWidth(SIDEBAR_WIDTH_MAX);

    m_transfersButton = m_sidebar->addPage(u"download"_s, tr("Transfers"));
    m_searchButton = m_sidebar->addPage(u"search"_s, tr("Search"));
    m_rssButton = m_sidebar->addPage(u"rss"_s, tr("RSS"));
    m_logButton = m_sidebar->addPage(u"file-text"_s, tr("Execution Log"));
    for (SidebarButton *button : {m_transfersButton, m_searchButton, m_rssButton, m_logButton})
        button->setCheckable(true);
    connect(m_transfersButton, &QAbstractButton::clicked, this, [this]
    {
        displayTransferTab();
        handlePageChanged();
    });
    connect(m_searchButton, &QAbstractButton::clicked, this, [this]
    {
        // A second click leaves the results and shows the recent searches
        if (m_searchWidget && (m_pages->currentWidget() == m_searchWidget))
            m_searchWidget->showStartPage();
        displaySearchTab();
        handlePageChanged();
    });
    connect(m_rssButton, &QAbstractButton::clicked, this, [this]
    {
        displayRSSTab();
        handlePageChanged();
    });
    connect(m_logButton, &QAbstractButton::clicked, this, [this]
    {
        displayExecutionLogTab();
        m_executionLog->showProblems();
        handlePageChanged();
    });

    const RSS::Folder *rootFolder = RSS::Session::instance()->rootFolder();
    m_rssButton->setCount(rootFolder->unreadCount());
    connect(rootFolder, &RSS::Item::unreadCountChanged, this, [this, rootFolder] { handleRSSUnreadCountUpdated(rootFolder->unreadCount()); });

    connect(Logger::instance(), &Logger::newProblem, this, &MainWindow::handleNewProblem);
    connect(Logger::instance(), &Logger::problemsChanged, this, &MainWindow::updateProblemCount);
    updateProblemCount();

    m_transferListFiltersWidget = new TransferListFiltersWidget(m_sidebar, m_transferListWidget, isDownloadTrackerFavicon());
    m_sidebar->setPageContent(m_transferListFiltersWidget);

    m_connectionPopover = new ConnectionPopover(this);
    connect(m_connectionPopover, &ConnectionPopover::connectionOptionsRequested, this, &MainWindow::showConnectionSettings);
    connect(m_sidebar->connectionButton(), &QAbstractButton::clicked, this, [this] { m_connectionPopover->popup(m_sidebar->connectionButton()); });
    connect(m_sidebar->optionsButton(), &QAbstractButton::clicked, this, &MainWindow::on_actionOptions_triggered);

    const auto *closeSidebarShortcut = new QShortcut(Qt::Key_Escape, m_sidebar, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(closeSidebarShortcut, &QShortcut::activated, this, [this]
    {
        if (m_isFloatingSidebarOpen)
            closeFloatingSidebar();
        else if (m_options)
            closeOptions();
    });

    m_sidebarScrim = new Scrim(m_ui->centralWidget);
    m_sidebarScrim->hide();
    connect(m_sidebarScrim, &Scrim::clicked, this, &MainWindow::closeFloatingSidebar);
}

void MainWindow::createAppMenu()
{
    // The actions stay in the hidden menu bar, but their shortcuts work only for visible widgets
    m_ui->menubar->setNativeMenuBar(false);
    m_ui->menubar->hide();
    const auto addShortcuts = [this](const auto &self, const QMenu *menu) -> void
    {
        for (QAction *action : asConst(menu->actions()))
        {
            if (const QMenu *subMenu = action->menu())
                self(self, subMenu);
            else if (!action->isSeparator() && (action != m_ui->actionDelete))
                addAction(action);
        }
    };
    for (const QAction *action : asConst(m_ui->menubar->actions()))
    {
        if (const QMenu *menu = action->menu())
            addShortcuts(addShortcuts, menu);
    }

    auto *menu = new QMenu(this);
    for (QMenu *subMenu : {m_ui->menuFile, m_ui->menuEdit, m_ui->menuView, m_ui->menuOptions})
        menu->addMenu(subMenu);
#ifdef ENABLE_PLUGINS
    menu->addMenu(m_ui->menuPlugins);
#endif
    menu->addMenu(m_ui->menuHelp);
    menu->addSeparator();
    m_ui->menuView->removeAction(m_ui->actionLock);
    menu->addAction(m_ui->actionLock);
    menu->addAction(m_ui->actionExit);
    m_sidebar->appMenuButton()->setMenu(menu);
}

void MainWindow::createFilterOptions()
{
    auto *panel = new FilterOptionsPanel(m_header->parentWidget());
    panel->addTitle(tr("Filter by:"));

    auto *group = new QActionGroup(this);
    const auto addColumn = [this, panel, group](const TransferListModel::Column column, const QString &name)
    {
        QAction *action = group->addAction(name);
        action->setCheckable(true);
        action->setChecked(column == m_filterColumn);
        connect(action, &QAction::triggered, this, [this, column]
        {
            m_filterColumn = column;
            applyTransferListFilter();
        });
        panel->addOption(action);
    };
    const auto columnName = [this](const TransferListModel::Column column)
    {
        return m_transferListWidget->getSourceModel()->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
    };
    m_filterColumn = TransferListModel::TR_NAME;
    addColumn(TransferListModel::TR_NAME, columnName(TransferListModel::TR_NAME));
    addColumn(TransferListModel::TR_SAVE_PATH, columnName(TransferListModel::TR_SAVE_PATH));
    addColumn(TransferListModel::TR_INFOHASH_V1, tr("Info hash"));

    panel->addSeparator();
    auto *useRegexAction = new QAction(tr("Use regular expressions"), this);
    useRegexAction->setCheckable(true);
    useRegexAction->setChecked(Preferences::instance()->getRegexAsFilteringPatternForTransferList());
    connect(useRegexAction, &QAction::toggled, this, [this](const bool checked)
    {
        Preferences::instance()->setRegexAsFilteringPatternForTransferList(checked);
        applyTransferListFilter();
    });
    connect(Preferences::instance(), &Preferences::changed, useRegexAction, [useRegexAction]
    {
        useRegexAction->setChecked(Preferences::instance()->getRegexAsFilteringPatternForTransferList());
    });
    panel->addOption(useRegexAction);

    m_header->setFilterOptions(panel);
}

void MainWindow::showDisplayMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setSeparatorsCollapsible(false);

    const auto addChoice = [this, menu](QActionGroup *group, const QString &text, const bool isChecked, const auto &apply)
    {
        QAction *action = menu->addAction(text, this, apply);
        action->setCheckable(true);
        action->setChecked(isChecked);
        group->addAction(action);
    };

    menu->addSection(tr("Row height"));
    auto *rowHeightGroup = new QActionGroup(menu);
    const bool isCompact = m_transferListWidget->isCompact();
    addChoice(rowHeightGroup, tr("Default"), !isCompact, [this] { m_transferListWidget->setCompact(false); });
    addChoice(rowHeightGroup, tr("Compact"), isCompact, [this] { m_transferListWidget->setCompact(true); });

    menu->addSeparator();
    menu->addSection(tr("Details"));
    auto *detailsGroup = new QActionGroup(menu);
    const auto setDetailsAtBottom = [this](const bool value)
    {
        m_storeDetailsAtBottom = value;
        updateLayoutMode();
    };
    addChoice(detailsGroup, tr("Details at the side"), !m_storeDetailsAtBottom.get(false), [setDetailsAtBottom] { setDetailsAtBottom(false); });
    addChoice(detailsGroup, tr("Details at the bottom"), m_storeDetailsAtBottom.get(false), [setDetailsAtBottom] { setDetailsAtBottom(true); });

    menu->addSeparator();
    menu->addSection(tr("Column visibility"));
    m_transferListWidget->fillColumnsMenu(menu, {TransferListModel::TR_SIZE, TransferListModel::TR_PROGRESS, TransferListModel::TR_STATUS
        , TransferListModel::TR_DLSPEED, TransferListModel::TR_UPSPEED, TransferListModel::TR_ETA, TransferListModel::TR_RATIO, TransferListModel::TR_CATEGORY});
    QMenu *allColumnsMenu = menu->addMenu(tr("All columns"));
    QList<int> allColumns;
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
        allColumns.append(i);
    m_transferListWidget->fillColumnsMenu(allColumnsMenu, allColumns);

    menu->addSeparator();
    menu->addAction(tr("Resize columns"), m_transferListWidget, &TransferListWidget::resizeColumnsToContents);

    const QPushButton *button = m_header->displayButton();
    menu->popup(button->mapToGlobal(QPoint(0, (button->height() + 4))));
}

void MainWindow::updateNavigation()
{
    m_searchButton->setVisible(m_storeSearchPageShown.get(true));
    m_rssButton->setVisible(m_storeRSSPageShown.get(true));
    m_logButton->setVisible(isExecutionLogEnabled() || !Logger::instance()->problems().isEmpty());
}

void MainWindow::updateConnectionStatus()
{
    if (m_isCleaningUp)
        return;

    const ConnectionPopover::Status status = ConnectionPopover::currentStatus();
    SidebarButton *button = m_sidebar->connectionButton();
    const QString name = ConnectionPopover::statusName(status);
    if (button->text() == name)
        return;

    button->setText(name);
    button->setIconName((status == ConnectionPopover::Status::Online) ? u"globe"_s : u"warning"_s);
}

void MainWindow::updateTransfersPage()
{
    if (m_isCleaningUp)
        return;

    const int totalCount = m_transferListWidget->getSourceModel()->rowCount();
    const int visibleCount = m_transferListWidget->model()->rowCount();
    const bool isEmpty = (totalCount == 0);

    m_transferListFiltersWidget->setSimplified(isEmpty);
    updateStatusBarVisibility();

    if (isEmpty)
    {
        m_listStack->setCurrentWidget(m_noTorrentsState);
    }
    else if (visibleCount == 0)
    {
        const QString filter = m_columnFilterEdit->text();
        m_nothingFoundState->setTitle(filter.isEmpty() ? tr("No torrents in this list") : tr("No torrents match “%1”.").arg(filter));
        m_clearFilterButton->setVisible(!filter.isEmpty());
        m_listStack->setCurrentWidget(m_nothingFoundState);
    }
    else
    {
        m_listStack->setCurrentWidget(m_transferListWidget);
    }

    if (m_pages->currentWidget() != m_transfersPage)
        return;

    m_header->setTitle(tr("Transfers"));
    m_header->setCount(isEmpty ? QString() : ((visibleCount == totalCount) ? QString::number(totalCount)
            : tr("%1 of %2", "e.g. 2 of 14 torrents").arg(visibleCount).arg(totalCount)));
    m_header->setTransferActionsVisible(true, isEmpty);
    updateDetailsPanel();
}

bool MainWindow::isDetailsFloating() const
{
    return !m_storeDetailsAtBottom.get(false) && (width() < FLOATING_DETAILS_WIDTH);
}

void MainWindow::setDetailsShown(const bool shown)
{
    if (isDetailsFloating())
    {
        const bool wasOpen = m_isFloatingDetailsOpen;
        m_isFloatingDetailsOpen = shown;
        updateDetailsPanel();
        if (shown && !wasOpen && m_detailsPanel->isVisible())
            Design::slideIn(m_detailsPanel, QPoint((isRightToLeft() ? -PANEL_SLIDE_DISTANCE : PANEL_SLIDE_DISTANCE), 0));
        return;
    }

    Preferences::instance()->setPropVisible(shown);
    updateDetailsPanel();
}

void MainWindow::showDetailsTab(const int tab)
{
    if (m_detailsPanel->isVisible() && (m_propertiesWidget->tabBar()->currentIndex() == tab))
    {
        setDetailsShown(false);
        return;
    }

    m_propertiesWidget->tabBar()->setCurrentIndex(tab);
    setDetailsShown(true);
}

void MainWindow::updateDetailsPanel()
{
    if (m_isCleaningUp)
        return;

    const bool isWanted = isDetailsFloating() ? m_isFloatingDetailsOpen : Preferences::instance()->getPropVisible();
    const qsizetype selectedCount = m_transferListWidget->selectionModel()->selectedRows().size();
    m_header->detailsButton()->setChecked(isWanted);
    m_detailsPanel->setVisible(isWanted && (selectedCount == 1) && m_propertiesWidget->getCurrentTorrent());
}

void MainWindow::updateLayoutMode()
{
    if (m_isCleaningUp || !m_header)
        return;

    // Sidebar
    const bool isNarrow = (width() < FLOATING_SIDEBAR_WIDTH);
    const bool isSidebarWanted = Preferences::instance()->isFiltersSidebarVisible();
    const bool isSidebarDocked = (m_splitter->indexOf(m_sidebar) >= 0);
    m_isNarrow = isNarrow;
    m_header->setNarrow(isNarrow);
    if (isNarrow && isSidebarDocked)
    {
        m_sidebar->hide();
        m_sidebar->setParent(m_ui->centralWidget);
        m_sidebar->hide();
    }
    else if (!isNarrow && !isSidebarDocked)
    {
        closeFloatingSidebar();
        m_splitter->insertWidget(0, m_sidebar);
        m_splitter->setStretchFactor(0, 0);
        m_splitter->setStretchFactor(1, 1);
        const int savedWidth = Preferences::instance()->getFiltersSidebarWidth();
        const int sidebarWidth = (savedWidth < SIDEBAR_WIDTH_MIN) ? Design::Size::SIDEBAR : qMin(savedWidth, SIDEBAR_WIDTH_MAX);
        m_splitter->setSizes({sidebarWidth, (width() - sidebarWidth)});
    }
    if (!isNarrow)
        m_sidebar->setVisible(isSidebarWanted);

    const bool isSidebarVisible = !isNarrow && isSidebarWanted;
    m_header->setSidebarButtonVisible(!isSidebarVisible && !m_options);
    if (m_options)
        m_options->setNarrow(!isSidebarVisible);
    m_contentArea->layout()->setContentsMargins((isSidebarVisible ? 0 : CONTENT_MARGIN), 0, CONTENT_MARGIN, CONTENT_MARGIN);

    // Details
    const bool isFloating = isDetailsFloating();
    const bool isDocked = (m_transfersSplitter->indexOf(m_detailsPanel) >= 0);
    const Qt::Orientation orientation = m_storeDetailsAtBottom.get(false) ? Qt::Vertical : Qt::Horizontal;
    if (isFloating && isDocked)
    {
        m_detailsPanel->hide();
        m_detailsPanel->setParent(m_transfersPage);
        m_detailsPanel->setFloating(true);
        m_isFloatingDetailsOpen = false;
    }
    else if (!isFloating && (!isDocked || (m_transfersSplitter->orientation() != orientation)))
    {
        m_detailsPanel->setFloating(false);
        m_transfersSplitter->setOrientation(orientation);
        m_transfersSplitter->insertWidget(1, m_detailsPanel);
        m_transfersSplitter->setStretchFactor(0, 1);
        m_transfersSplitter->setStretchFactor(1, 0);
    }
    if (!isFloating && (!isDocked || !m_detailsPanel->isVisible()))
    {
        const int detailsSize = m_storeDetailsAtBottom.get(false) ? m_storeDetailsHeight.get(DETAILS_HEIGHT) : m_storeDetailsWidth.get(Design::Size::DETAILS);
        const int totalSize = m_storeDetailsAtBottom.get(false) ? m_transfersPage->height() : m_transfersPage->width();
        m_transfersSplitter->setSizes({qMax(1, (totalSize - detailsSize)), detailsSize});
    }
    m_propertiesWidget->setWide(m_storeDetailsAtBottom.get(false));

    updateDetailsPanel();
    updateFloatingPanels();
}

void MainWindow::updateFloatingPanels()
{
    if (m_transfersPage && (m_transfersSplitter->indexOf(m_detailsPanel) < 0))
    {
        const int panelWidth = qMin(Design::Size::DETAILS, m_transfersPage->width());
        const int left = isRightToLeft() ? 0 : (m_transfersPage->width() - panelWidth);
        m_detailsPanel->setGeometry(left, 0, panelWidth, m_transfersPage->height());
        m_detailsPanel->raise();
    }

    if (m_isFloatingSidebarOpen)
    {
        const QRect area = m_ui->centralWidget->rect();
        const int left = isRightToLeft() ? (area.width() - Design::Size::SIDEBAR) : 0;
        m_sidebarScrim->setGeometry(area);
        m_sidebar->setGeometry(left, 0, Design::Size::SIDEBAR, area.height());
    }
}

void MainWindow::openFloatingSidebar()
{
    if (!m_isNarrow || m_isFloatingSidebarOpen)
        return;

    m_isFloatingSidebarOpen = true;
    updateFloatingPanels();
    m_sidebarScrim->show();
    m_sidebarScrim->raise();
    m_sidebar->show();
    m_sidebar->raise();
    m_transfersButton->setFocus();
    Design::slideIn(m_sidebar, QPoint((isRightToLeft() ? PANEL_SLIDE_DISTANCE : -PANEL_SLIDE_DISTANCE), 0));
}

void MainWindow::closeFloatingSidebar()
{
    if (!m_isFloatingSidebarOpen)
        return;

    m_isFloatingSidebarOpen = false;
    m_sidebarScrim->hide();
    m_sidebar->hide();
    if (QWidget *page = m_pages->currentWidget())
        page->setFocus();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    GUIApplicationComponent<QMainWindow>::resizeEvent(event);
    updateLayoutMode();
}

void MainWindow::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    // The area around the page has the same color as the sidebar
    QPainter painter {this};
    painter.fillRect(rect(), Design::color(Design::Token::BgApp));
}

bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type())
    {
    case QEvent::Resize:
        if (object == m_transfersPage)
            updateFloatingPanels();
        break;

    case QEvent::ShortcutOverride:
    case QEvent::KeyPress:
        // Alt opens the menu only if no other key is used with it
        if (static_cast<QKeyEvent *>(event)->key() != Qt::Key_Alt)
            m_isAltPressedAlone = false;
        break;

    case QEvent::MouseButtonPress:
    case QEvent::Wheel:
        m_isAltPressedAlone = false;
        break;

    default:
        break;
    }

    return GUIApplicationComponent<QMainWindow>::eventFilter(object, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    m_dropTarget->handleDragEnter(event);
}

void MainWindow::dragLeaveEvent([[maybe_unused]] QDragLeaveEvent *event)
{
    m_dropTarget->handleDragLeave();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    m_dropTarget->handleDrop(event);
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
#ifndef Q_OS_MACOS
    if ((event->key() == Qt::Key_Alt) && m_isAltPressedAlone)
    {
        m_isAltPressedAlone = false;
        if (m_isNarrow)
            openFloatingSidebar();
        if (m_sidebar->isVisible())
            m_sidebar->appMenuButton()->showMenu();
        return;
    }
#endif

    QMainWindow::keyReleaseEvent(event);
}

void MainWindow::manageCookies()
{
    auto *cookieDialog = new CookiesDialog(this);
    cookieDialog->setAttribute(Qt::WA_DeleteOnClose);
    cookieDialog->open();
}

bool MainWindow::defineUILockPassword()
{
    const std::optional<QString> newPassword = AutoExpandableDialog::getValidText(this, tr("UI lock password"), tr("Please type the UI lock password:"), {}
            , [](const QString &text) { return (text.size() < 3) ? tr("The password must be at least 3 characters long") : QString(); }
            , Qt::ImhNone, QLineEdit::Password);
    if (!newPassword)
        return false;

    Preferences::instance()->setUILockPassword(Utils::Password::PBKDF2::generate(*newPassword));
    return true;
}

void MainWindow::clearUILockPassword()
{
    const QMessageBox::StandardButton answer = QMessageBox::question(this, tr("Clear the password")
        , tr("Are you sure you want to clear the password?"), (QMessageBox::Yes | QMessageBox::No), QMessageBox::No);
    if (answer == QMessageBox::Yes)
        Preferences::instance()->setUILockPassword({});
}

void MainWindow::on_actionLock_triggered()
{
    Preferences *const pref = Preferences::instance();

    // Check if there is a password
    if (pref->getUILockPassword().isEmpty())
    {
        if (!defineUILockPassword())
            return;
    }

    // Lock the interface
    m_uiLocked = true;
    pref->setUILocked(true);
    populateDesktopIntegrationMenu();
    hide();
}

void MainWindow::handleRSSUnreadCountUpdated(int count)
{
    if (!m_isCleaningUp)
        m_rssButton->setCount(count);
}

void MainWindow::displayRSSTab(bool enable)
{
    if (enable)
    {
        if (!m_rssWidget)
        {
            m_rssWidget = new RSSWidget(app(), m_pages);
            connect(m_rssWidget.data(), &RSSWidget::unreadCountUpdated, this, &MainWindow::handleRSSUnreadCountUpdated);
            connect(m_rssWidget.data(), &RSSWidget::viewChanged, this, [this]
            {
                if (m_pages->currentWidget() == m_rssWidget)
                    updatePageView();
            });
            m_pages->addWidget(m_rssWidget);
        }
    }
    else
    {
        delete m_rssWidget;
    }
}

void MainWindow::showFilterContextMenu()
{
    const Preferences *pref = Preferences::instance();

    QMenu *menu = m_columnFilterEdit->createStandardContextMenu();
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addSeparator();

    QAction *useRegexAct = menu->addAction(tr("Use regular expressions"));
    useRegexAct->setCheckable(true);
    useRegexAct->setChecked(pref->getRegexAsFilteringPatternForTransferList());
    connect(useRegexAct, &QAction::toggled, pref, &Preferences::setRegexAsFilteringPatternForTransferList);
    connect(useRegexAct, &QAction::toggled, this, &MainWindow::applyTransferListFilter);

    menu->popup(QCursor::pos());
}

void MainWindow::displaySearchTab(bool enable)
{
    Preferences::instance()->setSearchEnabled(enable);
    if (enable)
    {
        if (!m_searchWidget)
        {
            m_searchWidget = new SearchWidget(app(), this);
            connect(m_searchWidget, &SearchWidget::searchFinished, this, [this](const bool failed)
            {
                if (app()->desktopIntegration()->isNotificationsEnabled() && (currentTabWidget() != m_searchWidget))
                {
                    if (failed)
                        app()->desktopIntegration()->showNotification(tr("Search Engine"), tr("Search has failed"));
                    else
                        app()->desktopIntegration()->showNotification(tr("Search Engine"), tr("Search has finished"));
                }
            });
            connect(m_searchWidget, &SearchWidget::viewChanged, this, &MainWindow::updatePageView);
            m_pages->addWidget(m_searchWidget);
        }
    }
    else
    {
        delete m_searchWidget;
    }
}

void MainWindow::toggleFocusBetweenLineEdits()
{
    if (m_columnFilterEdit->hasFocus() && m_propertiesWidget->isVisible() && (m_propertiesWidget->tabBar()->currentIndex() == PropTabBar::FilesTab))
    {
        m_propertiesWidget->contentFilterLine()->setFocus();
        m_propertiesWidget->contentFilterLine()->selectAll();
    }
    else
    {
        m_header->showFilterField();
    }
}

void MainWindow::on_actionDocumentation_triggered() const
{
    QDesktopServices::openUrl(QUrl(u"https://wiki.qbittorrent.org"_s));
}

void MainWindow::handlePageChanged()
{
    if (m_isCleaningUp)
        return;

    const QWidget *page = m_pages->currentWidget();
    m_transfersButton->setChecked(page == m_transfersPage);
    m_searchButton->setChecked((m_searchWidget && (page == m_searchWidget)) || (m_noPythonState && (page == m_noPythonState)));
    m_rssButton->setChecked(m_rssWidget && (page == m_rssWidget));
    m_logButton->setChecked(m_executionLog && (page == m_executionLog));
    if (m_options && (page != m_options))
        leaveOptions();
    updateLayoutMode();

    if (page == m_transfersPage)
    {
        m_header->show();
        m_header->setFixedHeight(Design::Size::PAGE_HEADER);
        m_header->setBackButtonVisible(false);
        m_sidebar->setNavigationVisible(true);
        m_header->setPageActions(nullptr);
        m_sidebar->setPageContent(m_transferListFiltersWidget);
        updateTransfersPage();
        m_propertiesWidget->loadDynamicData();
        return;
    }

    m_header->setTransferActionsVisible(false, false);
    m_header->setSelectionCount(0);
    m_header->setCount({});
    updateStatusBarVisibility();
    updatePageView();
    if (m_searchWidget && (page == m_searchWidget))
        m_searchWidget->giveFocusToSearchInput();
    if (m_problemToast && m_executionLog && (page == m_executionLog))
        m_problemToast->leave();
}

void MainWindow::updatePageView()
{
    const QWidget *page = m_pages->currentWidget();
    PageView view;
    if (m_searchWidget && (page == m_searchWidget))
    {
        view = m_searchWidget->currentView();
        m_searchButton->setChecked(view.isNavigationHighlighted);
    }
    else if (m_noPythonState && (page == m_noPythonState))
    {
        view.title = tr("Search");
    }
    else if (m_rssWidget && (page == m_rssWidget))
    {
        view = m_rssWidget->currentView();
    }
    else if (m_executionLog && (page == m_executionLog))
    {
        view.title = tr("Execution Log");
        view.actions = m_executionLog->headerActions();
    }
    else if (m_options && (page == m_options))
    {
        view = m_options->currentView();
    }
    else
    {
        // The transfer list has its own header
        return;
    }

    m_header->setVisible(view.headerHeight > 0);
    m_header->setFixedHeight(view.headerHeight);
    m_header->setTitle(view.title);
    m_header->setCount((view.count > 0) ? QString::number(view.count) : QString());
    m_header->setBackButtonVisible(view.isSubpage);
    m_header->setPageActions(view.actions);
    m_sidebar->setNavigationVisible(view.isNavigationVisible);
    m_sidebar->setPageContent(view.sidebarContent);
}

void MainWindow::saveSettings() const
{
    auto *pref = Preferences::instance();
    pref->setMainGeometry(saveGeometry());
    m_propertiesWidget->saveSettings();
}

void MainWindow::saveSplitterSettings() const
{
    // The width of a floating panel is not the choice of the user
    if (m_splitter->indexOf(m_sidebar) >= 0)
    {
        if (const int width = m_splitter->sizes().value(0); width > 0)
            Preferences::instance()->setFiltersSidebarWidth(width);
    }
}

void MainWindow::cleanup()
{
    m_isCleaningUp = true;
    qApp->removeEventFilter(this);

    if (!m_neverShown)
    {
        saveSettings();
        saveSplitterSettings();
    }

    // delete RSSWidget explicitly to avoid crash in
    // handleRSSUnreadCountUpdated() at application shutdown
    delete m_rssWidget;

    delete m_executableWatcher;

    m_preventTimer->stop();
    delete m_pwr;

#if (defined(Q_OS_WIN) || defined(Q_OS_MACOS))
    if (m_programUpdateTimer)
        m_programUpdateTimer->stop();
#endif

    // remove all child widgets
    while (auto *w = findChild<QWidget *>())
        delete w;
}

void MainWindow::loadSettings()
{
    const auto *pref = Preferences::instance();

    if (const QByteArray mainGeo = pref->getMainGeometry();
        !mainGeo.isEmpty() && restoreGeometry(mainGeo))
    {
        m_posInitialized = true;
    }
}

void MainWindow::desktopNotificationClicked()
{
    if (isHidden())
    {
        if (m_uiLocked)
        {
            // Ask for UI lock password
            if (!unlockUI())
                return;
        }
        show();
        if (isMinimized())
            showNormal();
    }

    raise();
    activateWindow();
}

void MainWindow::createKeyboardShortcuts()
{
    m_ui->actionCreateTorrent->setShortcut(QKeySequence::New);
    m_ui->actionOpen->setShortcut(QKeySequence::Open);
    m_ui->actionDelete->setShortcut(Utils::KeySequence::deleteItem());
    m_ui->actionDelete->setShortcutContext(Qt::WidgetShortcut);  // nullify its effect: delete key event is handled by respective widgets, not here
    m_ui->actionDownloadFromURL->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_O);
    m_ui->actionExit->setShortcut(Qt::CTRL | Qt::Key_Q);
    m_ui->actionLock->setShortcut(Qt::CTRL | Qt::Key_L);

    const auto *switchTransferShortcut = new QShortcut((Qt::ALT | Qt::Key_1), this);
    connect(switchTransferShortcut, &QShortcut::activated, this, &MainWindow::displayTransferTab);
    const auto *switchSearchShortcut = new QShortcut((Qt::ALT | Qt::Key_2), this);
    connect(switchSearchShortcut, &QShortcut::activated, this, qOverload<>(&MainWindow::displaySearchTab));
    const auto *switchRSSShortcut = new QShortcut((Qt::ALT | Qt::Key_3), this);
    connect(switchRSSShortcut, &QShortcut::activated, this, qOverload<>(&MainWindow::displayRSSTab));
    const auto *switchExecutionLogShortcut = new QShortcut((Qt::ALT | Qt::Key_4), this);
    connect(switchExecutionLogShortcut, &QShortcut::activated, this, &MainWindow::displayExecutionLogTab);
    const auto *switchSearchFilterShortcut = new QShortcut(QKeySequence::Find, m_transferListWidget);
    connect(switchSearchFilterShortcut, &QShortcut::activated, this, &MainWindow::toggleFocusBetweenLineEdits);
    const auto *switchSearchFilterShortcutAlternative = new QShortcut((Qt::CTRL | Qt::Key_E), m_transferListWidget);
    connect(switchSearchFilterShortcutAlternative, &QShortcut::activated, this, &MainWindow::toggleFocusBetweenLineEdits);

    const QList<std::pair<Qt::Key, PropTabBar::PropertyTab>> detailsShortcuts
    {
        {Qt::Key_G, PropTabBar::MainTab},
        {Qt::Key_C, PropTabBar::TrackersTab},
        {Qt::Key_R, PropTabBar::PeersTab},
        {Qt::Key_B, PropTabBar::URLSeedsTab},
        {Qt::Key_Z, PropTabBar::FilesTab},
        {Qt::Key_D, PropTabBar::SpeedTab}
    };
    for (const auto &[key, tab] : detailsShortcuts)
    {
        const auto *shortcut = new QShortcut((Qt::ALT | key), m_transfersPage);
        connect(shortcut, &QShortcut::activated, this, [this, tab] { showDetailsTab(tab); });
    }

    m_ui->actionDocumentation->setShortcut(QKeySequence::HelpContents);
    m_ui->actionOptions->setShortcut(Qt::ALT | Qt::Key_O);
    m_ui->actionStatistics->setShortcut(Qt::CTRL | Qt::Key_I);
    m_ui->actionStart->setShortcut(Qt::CTRL | Qt::Key_S);
    m_ui->actionStop->setShortcut(Qt::CTRL | Qt::Key_P);
    m_ui->actionPauseSession->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_P);
    m_ui->actionResumeSession->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_S);
    m_ui->actionBottomQueuePos->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_Minus);
    m_ui->actionDecreaseQueuePos->setShortcut(Qt::CTRL | Qt::Key_Minus);
    m_ui->actionIncreaseQueuePos->setShortcut(Qt::CTRL | Qt::Key_Plus);
    m_ui->actionTopQueuePos->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus);
#ifdef Q_OS_MACOS
    m_ui->actionMinimize->setShortcut(Qt::CTRL | Qt::Key_M);
    addAction(m_ui->actionMinimize);
#endif
}

// Keyboard shortcuts slots
void MainWindow::showTorrent(BitTorrent::Torrent *torrent)
{
    displayTransferTab();
    if (m_transferListWidget->selectTorrent(torrent))
        return;

    // A filter hides it
    m_columnFilterEdit->clear();
    m_transferListFiltersWidget->showAll();
    m_transferListWidget->selectTorrent(torrent);
}

bool MainWindow::isTransferListShown() const
{
    return isVisible() && (m_pages->currentWidget() == m_transfersPage);
}

void MainWindow::displayTransferTab()
{
    m_pages->setCurrentWidget(m_transfersPage);
    closeFloatingSidebar();
}

void MainWindow::displaySearchTab()
{
    QWidget *page = m_searchWidget;
    if (!m_searchWidget)
    {
        if (checkPython())
        {
            displaySearchTab(true);
            page = m_searchWidget;
        }
        else
        {
            page = m_noPythonState;
        }
    }

    m_ui->actionSearchWidget->setChecked(true);
    m_storeSearchPageShown = true;
    updateNavigation();
    m_pages->setCurrentWidget(page);
    if (m_searchWidget)
        delete m_noPythonState;
    closeFloatingSidebar();
}

void MainWindow::displayRSSTab()
{
    if (!m_rssWidget)
    {
        Preferences::instance()->setRSSWidgetVisible(true);
        displayRSSTab(true);
    }

    m_ui->actionRSSReader->setChecked(true);
    m_storeRSSPageShown = true;
    updateNavigation();
    m_pages->setCurrentWidget(m_rssWidget);
    closeFloatingSidebar();
}

void MainWindow::displayExecutionLogTab()
{
    if (!m_executionLog)
    {
        m_ui->actionExecutionLogs->setChecked(true);
        on_actionExecutionLogs_triggered(true);
    }

    m_pages->setCurrentWidget(m_executionLog);
    closeFloatingSidebar();
}

void MainWindow::updateStatusBarVisibility()
{
    // The status bar belongs to the transfer list
    const bool hasTorrents = m_transferListWidget->getSourceModel()->rowCount() > 0;
    m_statusBar->setVisible((m_pages->currentWidget() == m_transfersPage) && hasTorrents && Preferences::instance()->isStatusbarDisplayed());
}

void MainWindow::handleNewProblem(const Log::Problem &problem)
{
    if (!isVisible())
        return;

    m_problemToast = Toast::show(this, Toast::Type::Error, ProblemsWidget::titleOf(problem), tr("Show"));
    connect(m_problemToast, &Toast::actionTriggered, this, [this]
    {
        displayExecutionLogTab();
        m_executionLog->showProblems();
    });
}

void MainWindow::updateProblemCount()
{
    m_logButton->setCount(Logger::instance()->problems().size());
    updateNavigation();
}

// End of keyboard shortcuts slots

void MainWindow::on_actionSetGlobalSpeedLimits_triggered()
{
    auto *dialog = new SpeedLimitDialog {this};
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

// Necessary if we want to close the window
// in one time if "close to systray" is enabled
void MainWindow::on_actionExit_triggered()
{
    // UI locking enforcement.
    if (isHidden() && m_uiLocked)
        // Ask for UI lock password
        if (!unlockUI()) return;

    m_forceExit = true;
    close();
}

QWidget *MainWindow::currentTabWidget() const
{
    if (isMinimized() || !isVisible())
        return nullptr;
    if (m_pages->currentWidget() == m_transfersPage)
        return m_transferListWidget;
    return m_pages->currentWidget();
}

TransferListWidget *MainWindow::transferListWidget() const
{
    return m_transferListWidget;
}

bool MainWindow::unlockUI()
{
    if (m_unlockDlgShowing)
        return false;

    Preferences *const pref = Preferences::instance();

    // The main window is hidden, so the dialog takes its place on the screen
    UnlockDialog dialog {[pref](const QString &text) { return Utils::Password::PBKDF2::verify(pref->getUILockPassword(), text); }};
    if (m_posInitialized)
        dialog.restoreGeometry(saveGeometry());
    m_unlockDlgShowing = true;
    const bool isUnlocked = (dialog.exec() == QDialog::Accepted);
    m_unlockDlgShowing = false;
    if (!isUnlocked)
        return false;

    m_uiLocked = false;
    pref->setUILocked(false);
    populateDesktopIntegrationMenu();
    return true;
}

void MainWindow::notifyOfUpdate(const QString &)
{
    // Show restart message
    m_statusBar->showRestartRequired();
    LogMsg(tr("qBittorrent was just updated and needs to be restarted for the changes to be effective.")
                                   , Log::CRITICAL);
    // Delete the executable watcher
    delete m_executableWatcher;
    m_executableWatcher = nullptr;
}

#ifndef Q_OS_MACOS
// Toggle Main window visibility
void MainWindow::toggleVisibility()
{
    if (isHidden())
    {
        if (m_uiLocked && !unlockUI())  // Ask for UI lock password
            return;

        // Make sure the window is not minimized
        setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);

        // Then show it
        show();
        raise();
        activateWindow();
    }
    else
    {
        hide();
    }
}
#endif // Q_OS_MACOS

// Display About Dialog
void MainWindow::on_actionAbout_triggered()
{
    // About dialog
    if (m_aboutDlg)
    {
        m_aboutDlg->activateWindow();
    }
    else
    {
        m_aboutDlg = new AboutDialog(this);
        m_aboutDlg->setAttribute(Qt::WA_DeleteOnClose);
        m_aboutDlg->open();
    }
}

void MainWindow::on_actionStatistics_triggered()
{
    if (m_statsDlg)
    {
        m_statsDlg->activateWindow();
    }
    else
    {
        m_statsDlg = new StatsDialog(this);
        m_statsDlg->setAttribute(Qt::WA_DeleteOnClose);
        m_statsDlg->open();
    }
}

void MainWindow::showEvent(QShowEvent *e)
{
    qDebug("** Show Event **");
    e->accept();

    if (isVisible())
    {
        // preparations before showing the window

        if (m_neverShown)
        {
            m_propertiesWidget->readSettings();
            m_neverShown = false;
        }

        if (currentTabWidget() == m_transferListWidget)
            m_propertiesWidget->loadDynamicData();

        // Make sure the window is initially centered
        if (!m_posInitialized)
        {
            move(Utils::Gui::screenCenter(this));
            m_posInitialized = true;
        }
    }
    else
    {
        // to avoid blank screen when restoring from tray icon
        show();
    }
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Alt) && !event->isAutoRepeat())
        m_isAltPressedAlone = true;

    if ((event->key() == Qt::Key_Escape) && isDetailsFloating() && m_isFloatingDetailsOpen)
    {
        setDetailsShown(false);
        m_transferListWidget->setFocus();
        return;
    }

    if (event->matches(QKeySequence::Paste))
    {
        const QMimeData *mimeData = QGuiApplication::clipboard()->mimeData();
        if (mimeData->hasText())
        {
            const QStringList lines = mimeData->text().split(u'\n', Qt::SkipEmptyParts);
            QStringList links;
            for (QString line : lines)
            {
                line = line.trimmed();
                if (Utils::Misc::isTorrentLink(line))
                    links.append(line);
            }
            if (!links.isEmpty())
            {
                app()->addTorrentManager()->addTorrents(links);
                return;
            }
        }
        Toast::show(this, Toast::Type::Info, tr("No torrent link in the clipboard."));
        return;
    }

    QMainWindow::keyPressEvent(event);
}

// Called when we close the program
void MainWindow::closeEvent(QCloseEvent *e)
{
    Preferences *const pref = Preferences::instance();
#ifdef Q_OS_MACOS
    if (!m_forceExit)
    {
        e->ignore();

        if (m_hideOnFullScreenExit)
            return;

        if (isFullScreen())
        {
            m_hideOnFullScreenExit = true;
            // Let AppKit close the full-screen window while keeping the Qt window alive.
            MacUtils::closeNativeWindow(this);
        }
        else
        {
            hide();
        }
        return;
    }
#else
    const bool goToSystrayOnExit = pref->closeToTray();
    if (!m_forceExit && app()->desktopIntegration()->isActive() && goToSystrayOnExit && !this->isHidden())
    {
        e->ignore();
        QMetaObject::invokeMethod(this, &QWidget::hide, Qt::QueuedConnection);
        if (!pref->closeToTrayNotified())
        {
            app()->desktopIntegration()->showNotification(tr("qBittorrent is closed to tray"), tr("This behavior can be changed in the settings. You won't be reminded again."));
            pref->setCloseToTrayNotified(true);
        }
        return;
    }
#endif // Q_OS_MACOS

    const QList<BitTorrent::Torrent *> allTorrents = BitTorrent::Session::instance()->torrents();
    const bool hasActiveTorrents = std::ranges::any_of(allTorrents, [](const BitTorrent::Torrent *torrent)
    {
        return torrent->isActive();
    });
    if (pref->confirmOnExit() && hasActiveTorrents)
    {
        if (e->spontaneous() || m_forceExit)
        {
            if (!isVisible())
                show();
            QMessageBox confirmBox {QMessageBox::Question, tr("Exiting qBittorrent")
                    , tr("Some files are currently transferring."), QMessageBox::NoButton, this};
            // Split it because the last sentence is used in the WebUI
            confirmBox.setInformativeText(tr("Are you sure you want to quit qBittorrent?"));
            confirmBox.setCheckBox(new QCheckBox(tr("Never show again")));
            QPushButton *keepRunningButton = confirmBox.addButton(tr("Keep running"), QMessageBox::RejectRole);
            QPushButton *quitButton = confirmBox.addButton(tr("Quit"), QMessageBox::AcceptRole);
            confirmBox.setDefaultButton(quitButton);
            confirmBox.setEscapeButton(keepRunningButton);
            confirmBox.exec();
            if (confirmBox.clickedButton() != quitButton)
            {
                // Cancel exit
                e->ignore();
                m_forceExit = false;
                return;
            }
            if (confirmBox.checkBox()->isChecked())
                // Remember choice
                Preferences::instance()->setConfirmOnExit(false);
        }
    }

    // Accept exit
    e->accept();
    qApp->exit();
}

// Display window to create a torrent
void MainWindow::on_actionCreateTorrent_triggered()
{
    createTorrentTriggered({});
}

void MainWindow::createTorrentTriggered(const Path &path)
{
    if (m_createTorrentDlg)
    {
        m_createTorrentDlg->updateInputPath(path);
        m_createTorrentDlg->activateWindow();
    }
    else
    {
        m_createTorrentDlg = new TorrentCreatorDialog(this, path);
        m_createTorrentDlg->setAttribute(Qt::WA_DeleteOnClose);
        m_createTorrentDlg->open();
    }
}

bool MainWindow::event(QEvent *e)
{
#ifdef Q_OS_MACOS
    if ((e->type() == QEvent::WindowStateChange) && m_hideOnFullScreenExit && !isFullScreen())
    {
        m_hideOnFullScreenExit = false;
        QMetaObject::invokeMethod(this, [this]
        {
            if (!m_forceExit)
                hide();
        }, Qt::QueuedConnection);
    }
#else
    switch (e->type())
    {
    case QEvent::WindowStateChange:
        qDebug("Window change event");
        // Now check to see if the window is minimised
        if (isMinimized())
        {
            qDebug("minimisation");
            Preferences *const pref = Preferences::instance();
            if (app()->desktopIntegration()->isActive() && pref->minimizeToTray())
            {
                qDebug() << "Has active window:" << (qApp->activeWindow() != nullptr);
                // Check if there is a modal window
                const QWidgetList allWidgets = QApplication::allWidgets();
                const bool hasModalWindow = std::ranges::any_of(allWidgets
                    , [](const QWidget *widget) { return widget->isModal(); });
                // Iconify if there is no modal window
                if (!hasModalWindow)
                {
                    qDebug("Minimize to Tray enabled, hiding!");
                    e->ignore();
                    QMetaObject::invokeMethod(this, &QWidget::hide, Qt::QueuedConnection);
                    if (!pref->minimizeToTrayNotified())
                    {
                        app()->desktopIntegration()->showNotification(tr("qBittorrent is minimized to tray"), tr("This behavior can be changed in the settings. You won't be reminded again."));
                        pref->setMinimizeToTrayNotified(true);
                    }
                    return true;
                }
            }
        }
        break;
    case QEvent::WindowDeactivate:
        m_isAltPressedAlone = false;
        break;
    default:
        break;
    }
#endif // Q_OS_MACOS

    return QMainWindow::event(e);
}

// Display a dialog to allow user to add
// torrents to download list
void MainWindow::on_actionOpen_triggered()
{
    openTorrentFiles();
}

bool MainWindow::openTorrentFiles()
{
    Preferences *const pref = Preferences::instance();
    // Open File Open Dialog
    // Note: it is possible to select more than one file
    const QStringList pathsList = QFileDialog::getOpenFileNames(this, tr("Open Torrent Files")
            , pref->getMainLastDir().data(),  tr("Torrent Files") + u" (*" + TORRENT_FILE_EXTENSION + u')');

    if (pathsList.isEmpty())
        return false;

    app()->addTorrentManager()->addTorrents(pathsList);

    // Save last dir to remember it
    const Path topDir {pathsList.at(0)};
    const Path parentDir = topDir.parentPath();
    pref->setMainLastDir(parentDir.isEmpty() ? topDir : parentDir);
    return true;
}

void MainWindow::activate()
{
    if (!m_uiLocked || unlockUI())
    {
        show();
        activateWindow();
        raise();
    }
}

void MainWindow::optionsSaved()
{
    LogMsg(tr("Options saved."));
    loadPreferences();
}

void MainWindow::showStatusBar(bool show)
{
    const bool hasTorrents = (m_transferListWidget->getSourceModel()->rowCount() > 0);
    m_statusBar->setVisible((m_pages->currentWidget() == m_transfersPage) && show && hasTorrents);
}

void MainWindow::showFiltersSidebar(const bool show)
{
    Preferences::instance()->setFiltersSidebarVisible(show);
    updateLayoutMode();
}

void MainWindow::loadPreferences()
{
    const Preferences *pref = Preferences::instance();

    // General
    showStatusBar(pref->isStatusbarDisplayed());

    m_transferListWidget->setAlternatingRowColors(pref->useAlternatingRowColors());
    m_propertiesWidget->getFilesList()->setAlternatingRowColors(pref->useAlternatingRowColors());
    m_propertiesWidget->getTrackerList()->setAlternatingRowColors(pref->useAlternatingRowColors());
    m_propertiesWidget->getPeerList()->setAlternatingRowColors(pref->useAlternatingRowColors());

    // Queueing System
    if (BitTorrent::Session::instance()->isQueueingSystemEnabled())
    {
        if (!m_ui->actionDecreaseQueuePos->isVisible())
        {
            m_transferListWidget->hideQueuePosColumn(false);
            m_ui->actionDecreaseQueuePos->setVisible(true);
            m_ui->actionIncreaseQueuePos->setVisible(true);
            m_ui->actionTopQueuePos->setVisible(true);
            m_ui->actionBottomQueuePos->setVisible(true);
            m_queueSeparatorMenu->setVisible(true);
        }
    }
    else
    {
        if (m_ui->actionDecreaseQueuePos->isVisible())
        {
            m_transferListWidget->hideQueuePosColumn(true);
            m_ui->actionDecreaseQueuePos->setVisible(false);
            m_ui->actionIncreaseQueuePos->setVisible(false);
            m_ui->actionTopQueuePos->setVisible(false);
            m_ui->actionBottomQueuePos->setVisible(false);
            m_queueSeparatorMenu->setVisible(false);
        }
    }

    // Torrent properties
    m_propertiesWidget->reloadPreferences();

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    if (pref->isUpdateCheckEnabled())
    {
        if (!m_programUpdateTimer)
        {
            m_programUpdateTimer = new QTimer(this);
            m_programUpdateTimer->setInterval(24h);
            m_programUpdateTimer->setSingleShot(true);
            connect(m_programUpdateTimer, &QTimer::timeout, this, [this]() { checkProgramUpdate(false); });
            m_programUpdateTimer->start();
        }
    }
    else
    {
        delete m_programUpdateTimer;
        m_programUpdateTimer = nullptr;
    }
#endif

#ifdef Q_OS_MACOS
    // Clear dock badge immediately if speed display is disabled
    if (!pref->isSpeedInDockEnabled())
        m_badger->updateSpeed(0, 0);
    m_statusItem->setVisible(pref->isMacOSMenuBarIconEnabled());
#endif

    qDebug("GUI settings loaded");
}

void MainWindow::loadSessionStats()
{
    const auto *btSession = BitTorrent::Session::instance();
    const BitTorrent::SessionStatus &status = btSession->status();
    m_downloadRate = Utils::Misc::friendlyUnit(status.payloadDownloadRate, true);
    m_uploadRate = Utils::Misc::friendlyUnit(status.payloadUploadRate, true);

    // update global information
#ifdef Q_OS_MACOS
    if (Preferences::instance()->isSpeedInDockEnabled())
        m_badger->updateSpeed(status.payloadDownloadRate, status.payloadUploadRate);
    if (Preferences::instance()->isMacOSMenuBarIconEnabled())
        m_statusItem->updateSpeed(status.payloadDownloadRate, status.payloadUploadRate);
#else
    refreshTrayIconTooltip();
#endif  // Q_OS_MACOS

    refreshWindowTitle();
}

void MainWindow::reloadTorrentStats(const QList<BitTorrent::Torrent *> &torrents)
{
    if (currentTabWidget() == m_transferListWidget)
    {
        if (torrents.contains(m_propertiesWidget->getCurrentTorrent()))
            m_propertiesWidget->loadDynamicData();
    }
}

void MainWindow::downloadFromURLList(const QStringList &urlList)
{
    app()->addTorrentManager()->addTorrents(urlList);
}

void MainWindow::populateDesktopIntegrationMenu()
{
    auto *menu = app()->desktopIntegration()->menu();
    menu->clear();

    if (m_uiLocked)
    {
        // The menu is filled again after that, so its action has to be done first
        connect(menu->addAction(tr("Unlock")), &QAction::triggered, this, &MainWindow::activate, Qt::QueuedConnection);
    }
#ifndef Q_OS_MACOS
    else
    {
        menu->addAction(m_ui->actionToggleVisibility);
    }
#endif
    if (!menu->isEmpty())
        menu->addSeparator();

    const auto addAction = [this, menu](QAction *action)
    {
        if (!m_uiLocked)
        {
            menu->addAction(action);
        }
        else if (action->isVisible())
        {
            // The window uses the same actions, so the menu gets a copy that is always off
            QAction *copiedAction = menu->addAction(action->icon(), action->text());
            copiedAction->setCheckable(action->isCheckable());
            copiedAction->setChecked(action->isChecked());
            copiedAction->setEnabled(false);
        }
    };

    addAction(m_ui->actionOpen);
    addAction(m_ui->actionDownloadFromURL);
    menu->addSeparator();

    addAction(m_ui->actionUseAlternativeSpeedLimits);
    addAction(m_ui->actionSetGlobalSpeedLimits);
    menu->addSeparator();

    addAction(m_ui->actionResumeSession);
    addAction(m_ui->actionPauseSession);

#ifndef Q_OS_MACOS
    menu->addSeparator();
    addAction(m_ui->actionExit);
#endif
}

void MainWindow::updateAltSpeedsBtn(const bool alternative)
{
    m_ui->actionUseAlternativeSpeedLimits->setChecked(alternative);
}

PropertiesWidget *MainWindow::propertiesWidget() const
{
    return m_propertiesWidget;
}

// Display Program Options
void MainWindow::on_actionOptions_triggered()
{
    if (!m_options)
    {
        m_options = new OptionsDialog(app(), m_pages);
        connect(m_options, &OptionsDialog::closeRequested, this, &MainWindow::closeOptions);
        connect(m_options, &OptionsDialog::searchFieldRequested, this, &MainWindow::openFloatingSidebar);
        connect(m_options, &OptionsDialog::rssDownloaderRequested, this, [this]
        {
            displayRSSTab();
            m_rssWidget->showDownloader();
        });
        connect(m_options, &OptionsDialog::searchPluginsRequested, this, [this]
        {
            auto *dialog = new SearchPluginSelectDialog(SearchPluginManager::instance(), this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->open();
        });
        m_pages->addWidget(m_options);
    }

    m_pages->setCurrentWidget(m_options);
    closeFloatingSidebar();
    m_options->focusNavigation();
}

void MainWindow::closeOptions()
{
    displayTransferTab();
    m_transferListWidget->setFocus();
}

void MainWindow::leaveOptions()
{
    if (!m_options->hasPendingChanges())
    {
        std::exchange(m_options, nullptr)->leave();
        return;
    }

    auto *messageBox = new QMessageBox(QMessageBox::Question, tr("Options")
        , tr("Some settings change only after Apply. Do you want to apply them now?")
        , QMessageBox::Cancel, this);
    messageBox->setAttribute(Qt::WA_DeleteOnClose);
    auto *applyButton = messageBox->addButton(QCoreApplication::translate("QPlatformTheme", "Apply"), QMessageBox::AcceptRole);
    auto *discardButton = messageBox->addButton(QCoreApplication::translate("QPlatformTheme", "Discard"), QMessageBox::ResetRole);
    messageBox->setDefaultButton(applyButton);
    connect(messageBox, &QDialog::finished, this, [this, messageBox, applyButton, discardButton]
    {
        if (!m_options)
            return;

        const QAbstractButton *button = messageBox->clickedButton();
        if ((button == discardButton) || ((button == applyButton) && m_options->applyPendingChanges()))
            std::exchange(m_options, nullptr)->leave();
        else
            m_pages->setCurrentWidget(m_options);
    });
    messageBox->open();
}

void MainWindow::on_actionShowStatusbar_triggered()
{
    const bool isVisible = static_cast<QAction *>(sender())->isChecked();
    Preferences::instance()->setStatusbarDisplayed(isVisible);
    showStatusBar(isVisible);
}

void MainWindow::on_actionShowFiltersSidebar_triggered(const bool checked)
{
    showFiltersSidebar(checked);
}

void MainWindow::on_actionSpeedInTitleBar_triggered()
{
    m_displaySpeedInTitle = static_cast<QAction *>(sender())->isChecked();
    Preferences::instance()->showSpeedInTitleBar(m_displaySpeedInTitle);
    refreshWindowTitle();
}

void MainWindow::on_actionRSSReader_triggered()
{
    const bool isShown = m_ui->actionRSSReader->isChecked();
    m_storeRSSPageShown = isShown;
    if (!isShown)
    {
        Preferences::instance()->setRSSWidgetVisible(false);
        displayRSSTab(false);
    }
    updateNavigation();
}

void MainWindow::on_actionSearchWidget_triggered()
{
    const bool isShown = m_ui->actionSearchWidget->isChecked();
    m_storeSearchPageShown = isShown;
    if (!isShown)
    {
        displaySearchTab(false);
        delete m_noPythonState;
    }
    updateNavigation();
}

bool MainWindow::checkPython()
{
    const Utils::ForeignApps::PythonInfo pyInfo = Utils::ForeignApps::pythonInfo();
    if (pyInfo.isValid() && pyInfo.isSupportedVersion())
        return true;

    Preferences::instance()->setSearchEnabled(false);

    if (!m_noPythonState)
    {
        m_noPythonState = new EmptyState(u"console"_s, this);
#ifdef Q_OS_WIN
        m_installPythonButton = m_noPythonState->addButton({}, tr("Install Python"), true);
        connect(m_installPythonButton, &QPushButton::clicked, this, &MainWindow::installPython);
#else
        connect(m_noPythonState->addButton({}, tr("Try again")), &QPushButton::clicked, this, [this]
        {
            displaySearchTab();
            handlePageChanged();
        }, Qt::QueuedConnection);
#endif
        m_pages->addWidget(m_noPythonState);
    }

    if (!pyInfo.isValid())
    {
        m_noPythonState->setTitle(tr("Missing Python Runtime"));
        m_noPythonState->setText(tr("Python is required to use the search engine but it does not seem to be installed."));
    }
    else
    {
        m_noPythonState->setTitle(tr("Old Python Runtime"));
        m_noPythonState->setText(tr("Your Python version (%1) is outdated. Please upgrade to latest version for search engines to work.\nMinimum requirement: %2.")
                .arg(pyInfo.version.toString(), Utils::ForeignApps::PythonInfo::MINIMUM_SUPPORTED_VERSION.toString()));
    }
    return false;
}

// Display an input dialog to prompt user for
// an url
void MainWindow::on_actionDownloadFromURL_triggered()
{
    if (!m_downloadFromURLDialog)
    {
        m_downloadFromURLDialog = new DownloadFromURLDialog(this);
        m_downloadFromURLDialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_downloadFromURLDialog.data(), &DownloadFromURLDialog::urlsReadyToBeDownloaded, this, &MainWindow::downloadFromURLList);
        connect(m_downloadFromURLDialog.data(), &DownloadFromURLDialog::browseRequested, this, [this]
        {
            // The dialog stays open when no file is chosen
            if (openTorrentFiles() && m_downloadFromURLDialog && !m_downloadFromURLDialog->hasLinks())
                m_downloadFromURLDialog->reject();
        });
        m_downloadFromURLDialog->open();
    }
}

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
void MainWindow::handleUpdateCheckFinished(ProgramUpdater *updater, const bool invokedByUser)
{
    m_ui->actionCheckForUpdates->setEnabled(true);
    m_ui->actionCheckForUpdates->setText(tr("&Check for Updates"));
    m_ui->actionCheckForUpdates->setToolTip(tr("Check for program updates"));

    const auto cleanup = [this, updater]()
    {
        if (m_programUpdateTimer)
            m_programUpdateTimer->start();
        updater->deleteLater();
    };

    const ProgramUpdater::Version newVersion = updater->getNewVersion();
    if (newVersion.isValid())
    {
        if (!invokedByUser && !isVisible())
        {
            app()->desktopIntegration()->showNotification(tr("qBittorrent Update Available")
                , tr("Use Check for Updates to download version %1.").arg(newVersion.toString()));
            cleanup();
            return;
        }

        auto *msgBox = new QMessageBox {QMessageBox::Question, tr("qBittorrent Update Available")
            , (tr("A new version is available.") + u' ' + tr("Do you want to download %1?").arg(newVersion.toString()))
            , QMessageBox::No, this};
        msgBox->setAttribute(Qt::WA_DeleteOnClose);
        msgBox->setAttribute(Qt::WA_ShowWithoutActivating);
        msgBox->setWindowModality(Qt::NonModal);
        QPushButton *downloadButton = msgBox->addButton(tr("Download"), QMessageBox::AcceptRole);
        msgBox->setDefaultButton(downloadButton);
        connect(downloadButton, &QAbstractButton::clicked, updater, &ProgramUpdater::updateProgram);
        QPushButton *changelogButton = msgBox->addButton(tr("Open changelog..."), QMessageBox::HelpRole);
        changelogButton->setIcon(Design::icon(u"external-link"_s, Design::Token::TextPrimary));
        // The question stays open
        changelogButton->disconnect(msgBox);
        connect(changelogButton, &QAbstractButton::clicked, msgBox, [] { QDesktopServices::openUrl(QUrl(u"https://www.qbittorrent.org/news"_s)); });
        connect(msgBox, &QDialog::finished, this, cleanup);
        msgBox->show();
    }
    else
    {
        if (invokedByUser && updater->hasFailed())
        {
            auto *msgBox = new QMessageBox {QMessageBox::Warning, tr("Could not check for updates.")
                , tr("Check your internet connection, then try again."), QMessageBox::Close, this};
            msgBox->setAttribute(Qt::WA_DeleteOnClose);
            msgBox->setWindowModality(Qt::NonModal);
            QPushButton *tryAgainButton = msgBox->addButton(tr("Try again"), QMessageBox::AcceptRole);
            msgBox->setDefaultButton(tryAgainButton);
            connect(msgBox, &QDialog::finished, this, cleanup);
            // The timer is stopped again by the new check
            connect(tryAgainButton, &QAbstractButton::clicked, this, [this] { checkProgramUpdate(true); }, Qt::QueuedConnection);
            msgBox->show();
        }
        else if (invokedByUser)
        {
            auto *msgBox = new QMessageBox {QMessageBox::Information, u"qBittorrent"_s
                , tr("No updates available.\nYou are already using the latest version.")
                , QMessageBox::Ok, this};
            msgBox->setAttribute(Qt::WA_DeleteOnClose);
            msgBox->setWindowModality(Qt::NonModal);
            connect(msgBox, &QDialog::finished, this, cleanup);
            msgBox->show();
        }
        else
        {
            cleanup();
        }
    }
}
#endif

void MainWindow::toggleAlternativeSpeeds()
{
    BitTorrent::Session *const session = BitTorrent::Session::instance();
    session->setAltGlobalSpeedLimitEnabled(!session->isAltGlobalSpeedLimitEnabled());
}

void MainWindow::on_actionDonateMoney_triggered()
{
    QDesktopServices::openUrl(QUrl(u"https://www.qbittorrent.org/donate"_s));
}

void MainWindow::showConnectionSettings()
{
    on_actionOptions_triggered();
    m_options->showConnectionTab();
}

void MainWindow::minimizeWindow()
{
    setWindowState(windowState() | Qt::WindowMinimized);
}

void MainWindow::on_actionExecutionLogs_triggered(bool checked)
{
    if (checked)
    {
        Q_ASSERT(!m_executionLog);
        m_executionLog = new ExecutionLogWidget(executionLogMsgTypes(), {m_ui->actionNormalMessages, m_ui->actionInformationMessages
                , m_ui->actionWarningMessages, m_ui->actionCriticalMessages}, m_pages);
        const ProblemsWidget *problemsWidget = m_executionLog->problemsWidget();
        connect(problemsWidget, &ProblemsWidget::setLocationRequested, this, [this](const Log::Problem &problem)
        {
            BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(BitTorrent::TorrentID::fromString(problem.torrentID));
            if (!torrent)
            {
                Logger::instance()->removeProblem(problem.id);
                return;
            }

            const QDialog *dialog = m_transferListWidget->setTorrentsLocation({torrent});
            connect(dialog, &QDialog::accepted, this, [id = problem.id] { Logger::instance()->removeProblem(id); });
        });
        connect(problemsWidget, &ProblemsWidget::openFolderRequested, this, [](const Log::Problem &problem) { Utils::Gui::openPath(problem.path); });
        connect(problemsWidget, &ProblemsWidget::openOptionsRequested, this, &MainWindow::on_actionOptions_triggered);
        connect(problemsWidget, &ProblemsWidget::addTorrentRequested, this, &MainWindow::on_actionDownloadFromURL_triggered);
        m_pages->addWidget(m_executionLog);
    }
    else
    {
        delete m_executionLog;
    }

    m_ui->actionNormalMessages->setEnabled(checked);
    m_ui->actionInformationMessages->setEnabled(checked);
    m_ui->actionWarningMessages->setEnabled(checked);
    m_ui->actionCriticalMessages->setEnabled(checked);
    setExecutionLogEnabled(checked);
    updateNavigation();
}

void MainWindow::on_actionNormalMessages_triggered(const bool checked)
{
    if (!m_executionLog)
        return;

    const Log::MsgTypes flags = executionLogMsgTypes().setFlag(Log::NORMAL, checked);
    setExecutionLogMsgTypes(flags);
}

void MainWindow::on_actionInformationMessages_triggered(const bool checked)
{
    if (!m_executionLog)
        return;

    const Log::MsgTypes flags = executionLogMsgTypes().setFlag(Log::INFO, checked);
    setExecutionLogMsgTypes(flags);
}

void MainWindow::on_actionWarningMessages_triggered(const bool checked)
{
    if (!m_executionLog)
        return;

    const Log::MsgTypes flags = executionLogMsgTypes().setFlag(Log::WARNING, checked);
    setExecutionLogMsgTypes(flags);
}

void MainWindow::on_actionCriticalMessages_triggered(const bool checked)
{
    if (!m_executionLog)
        return;

    const Log::MsgTypes flags = executionLogMsgTypes().setFlag(Log::CRITICAL, checked);
    setExecutionLogMsgTypes(flags);
}

void MainWindow::on_actionAutoExit_toggled(const bool enabled)
{
    Preferences::instance()->setShutdownqBTWhenDownloadsComplete(enabled);
}

void MainWindow::on_actionAutoSuspend_toggled(const bool enabled)
{
    Preferences::instance()->setSuspendWhenDownloadsComplete(enabled);
}

void MainWindow::on_actionAutoHibernate_toggled(const bool enabled)
{
    Preferences::instance()->setHibernateWhenDownloadsComplete(enabled);
}

void MainWindow::on_actionAutoShutdown_toggled(const bool enabled)
{
    Preferences::instance()->setShutdownWhenDownloadsComplete(enabled);
}

void MainWindow::on_actionAutoReboot_toggled(const bool enabled)
{
    Preferences::instance()->setRebootWhenDownloadsComplete(enabled);
}

void MainWindow::updatePowerManagementState() const
{
    const auto *pref = Preferences::instance();
    const bool preventFromSuspendWhenDownloading = pref->preventFromSuspendWhenDownloading();
    const bool preventFromSuspendWhenSeeding = pref->preventFromSuspendWhenSeeding();

    const QList<BitTorrent::Torrent *> allTorrents = BitTorrent::Session::instance()->torrents();
    const bool inhibitSuspend = std::ranges::any_of(allTorrents, [&](const BitTorrent::Torrent *torrent)
    {
        if (preventFromSuspendWhenDownloading && (!torrent->isFinished() && !torrent->isStopped() && !torrent->isErrored() && torrent->hasMetadata()))
            return true;

        if (preventFromSuspendWhenSeeding && (torrent->isFinished() && !torrent->isStopped()))
            return true;

        return torrent->isMoving();
    });
    m_pwr->setActivityState(inhibitSuspend ? PowerManagement::ActivityState::Busy : PowerManagement::ActivityState::Idle);

    m_preventTimer->start(PREVENT_SUSPEND_INTERVAL);
}

void MainWindow::applyTransferListFilter()
{
    m_transferListWidget->applyFilter(m_columnFilterEdit->text(), static_cast<TransferListModel::Column>(m_filterColumn));
    updateTransfersPage();
}

void MainWindow::refreshWindowTitle()
{
    const auto *btSession = BitTorrent::Session::instance();
    if (btSession->isPaused())
    {
        const QString title = tr("[PAUSED] %1", "%1 is the rest of the window title").arg(m_windowTitle);
        setWindowTitle(title);
    }
    else
    {
        if (m_displaySpeedInTitle)
        {
            const QString title = tr("[D: %1, U: %2] %3", "D = Download; U = Upload; %3 is the rest of the window title")
                    .arg(m_downloadRate, m_uploadRate, m_windowTitle);
            setWindowTitle(title);
        }
        else
        {
            setWindowTitle(m_windowTitle);
        }
    }
}

void MainWindow::refreshTrayIconTooltip()
{
    const auto *btSession = BitTorrent::Session::instance();
    if (!btSession->isPaused())
    {
        const auto toolTip = u"%1\n%2"_s.arg(
                tr("DL speed: %1", "e.g: Download speed: 10 KiB/s").arg(m_downloadRate)
                , tr("UP speed: %1", "e.g: Upload speed: 10 KiB/s").arg(m_uploadRate));
        app()->desktopIntegration()->setToolTip(toolTip);
    }
    else
    {
        app()->desktopIntegration()->setToolTip(tr("Paused"));
    }
}

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
void MainWindow::checkProgramUpdate(const bool invokedByUser)
{
    if (m_programUpdateTimer)
        m_programUpdateTimer->stop();

    m_ui->actionCheckForUpdates->setEnabled(false);
    m_ui->actionCheckForUpdates->setText(tr("Checking for Updates..."));
    m_ui->actionCheckForUpdates->setToolTip(tr("Already checking for program updates in the background"));

    auto *updater = new ProgramUpdater(this);
    connect(updater, &ProgramUpdater::updateCheckFinished
        , this, [this, invokedByUser, updater]()
    {
        handleUpdateCheckFinished(updater, invokedByUser);
    });
    updater->checkForUpdates();
}
#endif

#ifdef Q_OS_WIN
void MainWindow::installPython()
{
    m_ui->actionSearchWidget->setEnabled(false);
    m_ui->actionSearchWidget->setToolTip(tr("Python installation in progress..."));
    if (m_noPythonState)
    {
        m_noPythonState->setText(tr("Python installation in progress..."));
        m_installPythonButton->setEnabled(false);
    }
    setCursor(Qt::WaitCursor);
    // Download python
    Net::DownloadManager::instance()->download(
            Net::DownloadRequest(PYTHON_INSTALLER_URL).saveToFile(true)
            , Preferences::instance()->useProxyForGeneralPurposes()
            , this, &MainWindow::pythonDownloadFinished);
}

bool MainWindow::verifyPythonInstaller(const Path &installerPath) const
{
    // Verify installer hash

    QFile file {installerPath.data()};
    if (!file.open(QIODevice::ReadOnly))
    {
        LogMsg((tr("Failed to open Python installer. File: \"%1\".").arg(installerPath.toString())), Log::WARNING);
        return false;
    }

    QCryptographicHash sha2Hash {QCryptographicHash::Sha256};
    sha2Hash.addData(&file);
    if (const QByteArray hashHex = sha2Hash.result().toHex(); hashHex != PYTHON_INSTALLER_SHA2_256)
    {
        LogMsg((tr("Failed SHA2-256 hash check for Python installer. File: \"%1\". Result hash: \"%2\". Expected hash: \"%3\".")
                .arg(installerPath.toString(), QString::fromLatin1(hashHex), QString::fromLatin1(PYTHON_INSTALLER_SHA2_256)))
            , Log::WARNING);
        return false;
    }

    return true;
}

void MainWindow::pythonDownloadFinished(const Net::DownloadResult &result)
{
    auto restoreWidgetsGuard = qScopeGuard([this]
    {
        m_ui->actionSearchWidget->setEnabled(true);
        m_ui->actionSearchWidget->setToolTip({});
        if (m_noPythonState)
        {
            m_installPythonButton->setEnabled(true);
            checkPython();
        }
        setCursor(Qt::ArrowCursor);
    });

    if (result.status != Net::DownloadStatus::Success)
    {
        QMessageBox::warning(
                    this, tr("Download error")
                    , tr("Python installer could not be downloaded. Error: %1.\nPlease install it manually.")
                    .arg(result.errorString));
        return;
    }

    const Path exePath = result.filePath + u".exe";
    if (!Utils::Fs::renameFile(result.filePath, exePath))
    {
        LogMsg(tr("Rename Python installer failed. Source: \"%1\". Destination: \"%2\".")
                .arg(result.filePath.toString(), exePath.toString())
            , Log::WARNING);
        return;
    }

    if (!verifyPythonInstaller(exePath))
        return;

    // launch installer
    auto *installer = new QProcess(this);
    installer->connect(installer, &QProcess::finished, this, [this, exePath, installer, restoreWidgetsGuard = std::move(restoreWidgetsGuard)](const int exitCode, const QProcess::ExitStatus exitStatus)
    {
        installer->deleteLater();

        if ((exitStatus == QProcess::NormalExit) && (exitCode == 0))
        {
            LogMsg(tr("Python installation success."), Log::INFO);

            // Delete installer
            std::ignore = Utils::Fs::removeFile(exePath);

            // Reload search engine
            if (Utils::ForeignApps::pythonInfo().isSupportedVersion())
            {
                displaySearchTab();
            }
        }
        else
        {
            const QString errorInfo = (exitStatus == QProcess::NormalExit)
                ? tr("Exit code: %1.").arg(QString::number(exitCode))
                : tr("Reason: installer crashed.");
            LogMsg(u"%1 %2"_s.arg(tr("Python installation failed."), errorInfo), Log::WARNING);
        }
    });
    LogMsg(tr("Launching Python installer. File: \"%1\".").arg(exePath.toString()), Log::INFO);
    installer->start(exePath.toString(), {u"/passive"_s});
}
#endif // Q_OS_WIN

#ifdef ENABLE_PLUGINS
void MainWindow::populatePluginsMenu()
{
    auto *pluginsEngine = PluginsEngine::instance();

    for (const PluginInfo &pluginInfo : asConst(pluginsEngine->allPlugins()))
    {
        if (pluginInfo.invocable && pluginInfo.enabled)
            addPluginsMenuItem(pluginInfo);
    }

    connect(pluginsEngine, &PluginsEngine::pluginInstalled, this
            , [this](const Path &, const PluginInfo &pluginInfo)
    {
        if (pluginInfo.invocable && pluginInfo.enabled)
            addPluginsMenuItem(pluginInfo);
    });

    connect(pluginsEngine, &PluginsEngine::pluginUninstalled, this
            , [this](const QString &pluginID)
    {
        removePluginsMenuItem(pluginID);
    });

    connect(pluginsEngine, &PluginsEngine::pluginUpdated, this
            , [this](const Path &, const PluginInfo &oldPluginInfo, const PluginInfo &newPluginInfo)
    {
        if (newPluginInfo.enabled && newPluginInfo.invocable)
        {
            if (QAction *action = m_pluginActions.value(oldPluginInfo.id))
                action->setText(newPluginInfo.name);
            else
                addPluginsMenuItem(newPluginInfo);
        }
        else
        {
            removePluginsMenuItem(oldPluginInfo.id);
        }
    });

    connect(pluginsEngine, &PluginsEngine::pluginEnabledChanged, this
            , [this, pluginsEngine](const QString &pluginID, bool isEnabled)
    {
        if (isEnabled)
        {
            if (const auto pluginInfo = pluginsEngine->pluginInfo(pluginID);
                    pluginInfo && pluginInfo->invocable)
            {
                addPluginsMenuItem(*pluginInfo);
            }
        }
        else
        {
            removePluginsMenuItem(pluginID);
        }
    });
}

void MainWindow::addPluginsMenuItem(const PluginInfo &pluginInfo)
{
    auto *pluginsEngine = PluginsEngine::instance();
    auto *action = m_ui->menuPlugins->addAction(pluginInfo.name, this
            , [pluginsEngine, pluginID = pluginInfo.id]
    {
        pluginsEngine->invokePlugin(pluginID);
    });
    m_pluginActions.insert(pluginInfo.id, action);
}

void MainWindow::removePluginsMenuItem(const QString &pluginID)
{
    if (QAction *action = m_pluginActions.take(pluginID))
    {
        m_ui->menuPlugins->removeAction(action);
        delete action;
    }
}

void MainWindow::managePlugins()
{
    auto *pluginsDialog = new PluginsDialog(PluginsEngine::instance(), this);
    pluginsDialog->setAttribute(Qt::WA_DeleteOnClose);
    pluginsDialog->open();
}
#endif
