/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2024  Vladimir Golovnev <glassez@yandex.ru>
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

#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include "base/net/proxytype.h"
#include "base/pathfwd.h"
#include "base/settingvalue.h"
#include "design/pageview.h"
#include "guiapplicationcomponent.h"

class QAbstractButton;
class QComboBox;
class QListWidget;
class QModelIndex;

class AdvancedSettings;
class ApplyBar;
class Banner;
class EmptyState;
class LineEdit;
class SettingsPage;
class Toast;
class WatchedFoldersModel;

// actions on double-click on torrents
enum DoubleClickAction
{
    TOGGLE_STOP = 0,
    OPEN_DEST = 1,
    PREVIEW_FILE = 2,
    NO_ACTION = 3,
    SHOW_OPTIONS = 4,
    SHOW_DETAILS = 5
};

namespace Ui
{
    class OptionsDialog;
}

// The options are a page of the main window. Most of them are saved at once.
class OptionsDialog final : public GUIApplicationComponent<QWidget>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(OptionsDialog)

    using ThisType = OptionsDialog;

    enum Tabs
    {
        TAB_UI,
        TAB_DOWNLOADS,
        TAB_NOTIFICATIONS,
        TAB_CONNECTION,
        TAB_SPEED,
        TAB_BITTORRENT,
        TAB_SEARCH,
        TAB_RSS,
        TAB_WEBUI,
        TAB_ADVANCED,

        PAGE_COUNT,

        // These settings can cut a connection, so they have their own button "Apply"
        GROUP_LISTENING_PORT,
        GROUP_PROXY,
        GROUP_WEBUI_SERVER,
        GROUP_WEBUI_AUTHENTICATION
    };

public:
    explicit OptionsDialog(IGUIApplication *app, QWidget *parent = nullptr);
    ~OptionsDialog() override;

    PageView currentView() const;
    void focusNavigation();
    // There is no room for the sidebar in a narrow window
    void setNarrow(bool value);

    bool hasPendingChanges() const;
    // Returns false if something has to be corrected first
    bool applyPendingChanges();
    // Saves the last change and deletes the page
    void leave();

public slots:
    void showConnectionTab();
    void showSpeedWidgetSetting();
    void showRSSTab();

signals:
    void closeRequested();
    void searchFieldRequested();
    void rssDownloaderRequested();
    void searchPluginsRequested();

private slots:
    void adjustProxyOptions();
    void changeSMTPEncryptionPortInfoLabel();
    void toggleComboRatioLimitAct();
    void updateStopConditionInfo();
    void sendTestEmail();
    void on_IpFilterRefreshBtn_clicked();
    void handleIPFilterParsed(bool error, int ruleCount);
    void on_banListButton_clicked();
    void on_IPSubnetWhitelistButton_clicked();
    void on_randomButton_clicked();
    void on_addWatchedFolderButton_clicked();
    void setLocale(const QString &localeStr);

#ifndef DISABLE_WEBUI
    void webUIHttpsCertChanged(const Path &path);
    void webUIHttpsKeyChanged(const Path &path);
    void on_registerDNSBtn_clicked();
    void onBtnWebUIAPIKeyCopyClicked();
    void onBtnWebUIAPIKeyRotateClicked();
    void onBtnWebUIAPIKeyDeleteClicked();
    void setupWebUIAPIKey();
    void updateWebUIError();
#endif

private:
    struct Input
    {
        QWidget *widget = nullptr;
        int group = 0;
        QVariant savedValue;
    };

    struct InputChange
    {
        QWidget *widget = nullptr;
        int group = 0;
        QVariant oldValue;
    };

    // The rows can be used only while the button is checked
    struct Dependency
    {
        QAbstractButton *button = nullptr;
        QList<QWidget *> rows;
    };

    // Navigation
    void createNavigation();
    SettingsPage *settingsPage(int page) const;
    void setCurrentPage(int page);
    void filterSettings(const QString &text);
    void showInput(QWidget *widget);

    // Inputs
    void addDependency(QAbstractButton *button, const QList<QWidget *> &rows);
    void updateDependencies();
    void watchInputs();
    void handleInputChanged(QWidget *widget, int group, int delay);
    void validateInputs();
    // The last saved value if the current one cannot be used
    QVariant validValue(const QWidget *widget) const;

    // Saving
    void updateApplyBars();
    bool applyGroup(int group);
    void restoreGroup(int group);
    void saveChanges();
    QList<InputChange> saveGroups(const QSet<int> &groups);
    void saveGroup(int group) const;

    // Watched folders
    void updateWatchedFolderRows();
    void editWatchedFolderOptions(const QModelIndex &index);
    void removeWatchedFolder(const QModelIndex &index);

    void loadBehaviorTabOptions();
    void saveBehaviorTabOptions() const;

    void loadDownloadsTabOptions();
    void saveDownloadsTabOptions() const;

    void loadNotificationsTabOptions();
    void saveNotificationsTabOptions() const;

    void loadConnectionTabOptions();
    void saveConnectionTabOptions() const;
    void saveListeningPortOptions() const;
    void saveProxyOptions() const;

    void loadSpeedTabOptions();
    void saveSpeedTabOptions() const;

    void loadBittorrentTabOptions();
    void saveBittorrentTabOptions() const;

    void loadRSSTabOptions();
    void saveRSSTabOptions() const;

    void loadSearchTabOptions();
    void saveSearchTabOptions() const;

#ifndef DISABLE_WEBUI
    void loadWebUITabOptions();
    void saveWebUITabOptions() const;
    void saveWebUIServerOptions() const;
    void saveWebUIAuthenticationOptions() const;
#endif // DISABLE_WEBUI

    // General options
    void initializeLanguageCombo();
    void initializeStyleCombo();
    void initializeColorSchemeOptions();
    QString getLocale() const;
    bool isSplashScreenDisabled() const;
#ifdef Q_OS_WIN
    bool WinStartup() const;
#endif
    // Downloads
    bool preAllocateAllFiles() const;
    bool useAdditionDialog() const;
    bool addTorrentsStopped() const;
    // Connection options
    int getPort() const;
    bool isUPnPEnabled() const;
    // Bittorrent options
    int getMaxConnections() const;
    int getMaxConnectionsPerTorrent() const;
    int getMaxUploads() const;
    int getMaxUploadsPerTorrent() const;
    bool isDHTEnabled() const;
    bool isLSDEnabled() const;
    int getEncryptionSetting() const;
    qreal getMaxRatio() const;
    int getMaxSeedingMinutes() const;
    int getMaxInactiveSeedingMinutes() const;
    // Proxy options
    bool isProxyEnabled() const;
    QString getProxyIp() const;
    unsigned short getProxyPort() const;
    QString getProxyUsername() const;
    QString getProxyPassword() const;
    Net::ProxyType getProxyType() const;
    // IP Filter
    bool isIPFilteringEnabled() const;
    Path getFilter() const;
    // Queueing system
    bool isQueueingSystemEnabled() const;
    int getMaxActiveDownloads() const;
    int getMaxActiveUploads() const;
    int getMaxActiveTorrents() const;
    // WebUI
#ifndef DISABLE_WEBUI
    bool isWebUIEnabled() const;
    QString webUIUsername() const;
    QString webUIPassword() const;
    bool webUIAuthenticationOk();
#endif

    Ui::OptionsDialog *m_ui = nullptr;
    SettingValue<int> m_storeCurrentPage;

    QPointer<QWidget> m_navigation;
    LineEdit *m_searchEdit = nullptr;
    QListWidget *m_pageList = nullptr;
    QPointer<QComboBox> m_pageCombo;
    EmptyState *m_noResultsState = nullptr;
    bool m_isNarrow = false;

    AdvancedSettings *m_advancedSettings = nullptr;
    WatchedFoldersModel *m_watchedFoldersModel = nullptr;
    QList<QWidget *> m_watchedFolderRows;
    Banner *m_mailErrorBanner = nullptr;

    QList<Input> m_inputs;
    QList<Dependency> m_dependencies;
    QSet<const QWidget *> m_invalidInputs;
    QSet<int> m_changedGroups;
    QMap<int, ApplyBar *> m_applyBars;
    QTimer m_saveTimer;
    QPointer<const Toast> m_toast;
    bool m_isRestoring = false;
    bool m_hasPendingChanges = false;

    bool m_refreshingIpFilter = false;

#ifndef DISABLE_WEBUI
    QString m_currentAPIKey;
    Banner *m_webUIErrorBanner = nullptr;
    // The WebUI starts as soon as the name and the password are right
    bool m_isWebUIServerWaiting = false;
#endif
};
