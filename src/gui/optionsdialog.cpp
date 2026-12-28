/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2024  Jonathan Ketchker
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

#include "optionsdialog.h"

#include <algorithm>
#include <chrono>
#include <limits>

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QComboBox>
#include <QFileDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimeEdit>
#include <QVBoxLayout>
#include <QStyleFactory>
#include <QSystemTrayIcon>

#ifdef Q_OS_WIN
#include <QProcess>
#endif

#include "base/bittorrent/session.h"
#include "base/bittorrent/sharelimits.h"
#include "base/exceptions.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/net/portforwarder.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/net/smtpclient.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_session.h"
#include "base/torrentfileguard.h"
#include "base/torrentfileswatcher.h"
#include "base/unicodestrings.h"
#include "base/utils/apikey.h"
#include "base/utils/compare.h"
#include "base/utils/io.h"
#include "base/utils/misc.h"
#include "base/utils/net.h"
#include "base/utils/password.h"
#include "base/utils/random.h"
#include "base/utils/sslkey.h"
#include "advancedsettings.h"
#include "banlistoptionsdialog.h"
#include "design/designicons.h"
#include "design/emptystate.h"
#include "design/feedback.h"
#include "design/navigationsidebar.h"
#include "design/settings.h"
#include "design/sidebaritemdelegate.h"
#include "interfaces/iguiapplication.h"
#include "ipsubnetwhitelistoptionsdialog.h"
#include "lineedit.h"
#include "ui_optionsdialog.h"
#include "uithemedialog.h"
#include "uithememanager.h"
#include "utils.h"
#include "watchedfolderoptionsdialog.h"
#include "watchedfoldersmodel.h"
#include "webui/webui.h"

#ifndef DISABLE_WEBUI
#include "base/net/dnsupdater.h"
#endif

#ifdef Q_OS_MACOS
#include "macutilities.h"
#endif

#ifdef Q_OS_WIN
#include "base/utils/os.h"
#endif

#define SETTINGS_KEY(name) u"OptionsDialog/" name

// Wait until the user stopped typing
const int SAVE_DELAY_TEXT = 800;
const int SAVE_DELAY_NUMBER = 500;
const int WEBUI_MIN_USERNAME_LENGTH = 3;
const int WEBUI_MIN_PASSWORD_LENGTH = 6;

namespace
{
    QStringList translatedWeekdayNames()
    {
        // return translated strings from Monday to Sunday in user selected locale

        const QLocale locale {Preferences::instance()->getLocale()};
        const QDate date {2018, 11, 5};  // Monday
        QStringList ret;
        for (int i = 0; i < 7; ++i)
            ret.append(locale.toString(date.addDays(i), u"dddd"_s));
        return ret;
    }

    // Returns -1 for the smallest value because it means that there is no limit
    int limitValue(const QSpinBox *spinBox)
    {
        return (spinBox->value() > spinBox->minimum()) ? spinBox->value() : -1;
    }

    bool isInput(const QWidget *widget)
    {
        if (const auto *lineEdit = qobject_cast<const QLineEdit *>(widget))
            return !lineEdit->isReadOnly();
        if (const auto *textEdit = qobject_cast<const QPlainTextEdit *>(widget))
            return !textEdit->isReadOnly();
        return qobject_cast<const QCheckBox *>(widget) || qobject_cast<const QComboBox *>(widget)
                || qobject_cast<const QAbstractSpinBox *>(widget) || qobject_cast<const FileSystemPathEdit *>(widget);
    }

    // Some inputs are made of others, for example a path field has a text field
    bool isPartOfInput(const QWidget *widget)
    {
        for (const QWidget *parent = widget->parentWidget(); parent && !qobject_cast<const SettingRow *>(parent); parent = parent->parentWidget())
        {
            if (isInput(parent))
                return true;
        }
        return false;
    }

    bool isPassword(const QWidget *widget)
    {
        const auto *lineEdit = qobject_cast<const QLineEdit *>(widget);
        return lineEdit && (lineEdit->echoMode() == QLineEdit::Password);
    }

    QVariant inputValue(const QWidget *widget)
    {
        if (const auto *checkBox = qobject_cast<const QCheckBox *>(widget))
            return checkBox->isChecked();
        if (const auto *comboBox = qobject_cast<const QComboBox *>(widget))
            return comboBox->currentIndex();
        if (const auto *spinBox = qobject_cast<const QSpinBox *>(widget))
            return spinBox->value();
        if (const auto *spinBox = qobject_cast<const QDoubleSpinBox *>(widget))
            return spinBox->value();
        if (const auto *timeEdit = qobject_cast<const QTimeEdit *>(widget))
            return timeEdit->time();
        if (const auto *lineEdit = qobject_cast<const QLineEdit *>(widget))
            return lineEdit->text();
        if (const auto *textEdit = qobject_cast<const QPlainTextEdit *>(widget))
            return textEdit->toPlainText();
        if (const auto *pathEdit = qobject_cast<const FileSystemPathEdit *>(widget))
            return pathEdit->selectedPath().data();
        return {};
    }

    void setInputValue(QWidget *widget, const QVariant &value)
    {
        if (auto *checkBox = qobject_cast<QCheckBox *>(widget))
            checkBox->setChecked(value.toBool());
        else if (auto *comboBox = qobject_cast<QComboBox *>(widget))
            comboBox->setCurrentIndex(value.toInt());
        else if (auto *spinBox = qobject_cast<QSpinBox *>(widget))
            spinBox->setValue(value.toInt());
        else if (auto *doubleSpinBox = qobject_cast<QDoubleSpinBox *>(widget))
            doubleSpinBox->setValue(value.toDouble());
        else if (auto *timeEdit = qobject_cast<QTimeEdit *>(widget))
            timeEdit->setTime(value.toTime());
        else if (auto *lineEdit = qobject_cast<QLineEdit *>(widget))
            lineEdit->setText(value.toString());
        else if (auto *textEdit = qobject_cast<QPlainTextEdit *>(widget))
            textEdit->setPlainText(value.toString());
        else if (auto *pathEdit = qobject_cast<FileSystemPathEdit *>(widget))
            pathEdit->setSelectedPath(Path(value.toString()));
    }

    SettingRow *rowOf(const QWidget *widget)
    {
        QWidget *parent = widget->parentWidget();
        while (parent && !qobject_cast<SettingRow *>(parent))
            parent = parent->parentWidget();
        return static_cast<SettingRow *>(parent);
    }

    // The rows after the first one belong to the switch in the first row
    QList<QWidget *> otherRows(const QWidget *card, const QWidget *firstControl)
    {
        QList<QWidget *> rows;
        const SettingRow *firstRow = rowOf(firstControl);
        for (SettingRow *row : asConst(card->findChildren<SettingRow *>()))
        {
            if (row != firstRow)
                rows.append(row);
        }
        return rows;
    }

#ifndef DISABLE_WEBUI
    bool isValidWebUIUsernameLength(const QString &username)
    {
        return (username.length() >= WEBUI_MIN_USERNAME_LENGTH);
    }

    bool isValidWebUIUsernameCharacterSet(const QString &username)
    {
        return !username.contains(u":");
    }

    bool isValidWebUIPasswordLength(const QString &password)
    {
        return (password.length() >= WEBUI_MIN_PASSWORD_LENGTH);
    }

    QString maskAPIKey(const QString &key)
    {
        Q_ASSERT(Utils::APIKey::isValid(key));
        if (!Utils::APIKey::isValid(key)) [[unlikely]]
            return {};

        return key.first(4) + QString((key.length() - 10), QChar(u'•')) + key.last(6);
    }
#endif

    // Shortcut for a frequently used signal that has more than one overload
    void (QComboBox::*qComboBoxCurrentIndexChanged)(int) = &QComboBox::currentIndexChanged;
}

OptionsDialog::OptionsDialog(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_ui {new Ui::OptionsDialog}
    , m_storeCurrentPage {SETTINGS_KEY(u"CurrentPage"_s)}
{
    m_ui->setupUi(this);

    m_advancedSettings = new AdvancedSettings(app, this);
    static_cast<QVBoxLayout *>(m_ui->tabAdvancedPage->widget()->layout())->insertWidget(0, m_advancedSettings);

    createNavigation();

    // Load options
    loadBehaviorTabOptions();
    loadDownloadsTabOptions();
    loadNotificationsTabOptions();
    loadConnectionTabOptions();
    loadSpeedTabOptions();
    loadBittorrentTabOptions();
    loadRSSTabOptions();
    loadSearchTabOptions();
#ifndef DISABLE_WEBUI
    loadWebUITabOptions();
#endif

    for (FileSystemPathEdit *pathEdit : asConst(findChildren<FileSystemPathEdit *>()))
    {
        if (auto *errorLabel = findChild<FieldError *>(pathEdit->objectName() + u"Error"))
            pathEdit->setErrorLabel(errorLabel);
    }

    m_saveTimer.setSingleShot(true);
    connect(&m_saveTimer, &QTimer::timeout, this, &ThisType::saveChanges);
    watchInputs();
    updateDependencies();
    validateInputs();

    m_applyBars =
    {
        {GROUP_LISTENING_PORT, m_ui->applyListeningPort},
        {GROUP_PROXY, m_ui->applyProxy},
        {GROUP_WEBUI_SERVER, m_ui->applyWebUIServer},
        {GROUP_WEBUI_AUTHENTICATION, m_ui->applyWebUIAuth}
    };
    for (const auto &[group, applyBar] : asConst(m_applyBars).asKeyValueRange())
    {
        connect(applyBar, &ApplyBar::applied, this, [this, group] { applyGroup(group); });
        connect(applyBar, &ApplyBar::canceled, this, [this, group] { restoreGroup(group); });
    }

    const auto *closeShortcut = new QShortcut(Qt::Key_Escape, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
    connect(closeShortcut, &QShortcut::activated, this, &ThisType::closeRequested);
    const auto *searchShortcut = new QShortcut(QKeySequence::Find, this);
    connect(searchShortcut, &QShortcut::activated, this, [this]
    {
        emit searchFieldRequested();
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
    });

    setCurrentPage(m_storeCurrentPage.get(TAB_UI));
}

OptionsDialog::~OptionsDialog()
{
    // The user can leave the page before the last change was saved
    if (m_saveTimer.isActive())
        saveChanges();

    delete m_navigation;
    delete m_pageCombo;
    delete m_ui;
}

void OptionsDialog::createNavigation()
{
    const QList<std::pair<QString, QString>> pages =
    {
        {tr("Behavior"), u"sliders"_s},
        {tr("Downloads"), u"download"_s},
        {tr("Notifications"), u"bell"_s},
        {tr("Connection"), u"globe"_s},
        {tr("Speed"), u"gauge"_s},
        {tr("BitTorrent"), u"peers"_s},
        {tr("Search"), u"search"_s},
        {tr("RSS"), u"rss"_s},
        {tr("WebUI"), u"server"_s},
        {tr("Advanced"), u"settings"_s}
    };

    m_navigation = new QWidget;
    m_navigation->hide();
    auto *backButton = new SidebarButton(u"chevron-left"_s, tr("Back to transfers"), m_navigation);
    connect(backButton, &QAbstractButton::clicked, this, &ThisType::closeRequested);

    m_searchEdit = new LineEdit(m_navigation);
    m_searchEdit->setProperty("search", true);
    m_searchEdit->setPlaceholderText(tr("Search options"));
    m_searchEdit->setAccessibleName(tr("Search options"));
    m_searchEdit->setFixedHeight(Design::Size::CONTROL);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &ThisType::filterSettings);

    m_pageList = new QListWidget(m_navigation);
    m_pageList->setFrameShape(QFrame::NoFrame);
    m_pageList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pageList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_pageList->setMouseTracking(true);
    m_pageList->setAccessibleName(tr("Options"));
    m_pageList->setItemDelegate(new SidebarItemDelegate(m_pageList));
    m_pageList->viewport()->setAutoFillBackground(false);

    m_pageCombo = new QComboBox;
    m_pageCombo->hide();
    m_pageCombo->setAccessibleName(tr("Options"));

    for (int page = 0; page < PAGE_COUNT; ++page)
    {
        const auto &[title, iconName] = pages[page];
        auto *item = new QListWidgetItem(Design::icon(iconName), title, m_pageList);
        item->setData(SidebarItemDelegate::CountRole, 0);
        settingsPage(page)->setTitle(title);
#ifdef DISABLE_WEBUI
        if (page == TAB_WEBUI)
        {
            item->setHidden(true);
            continue;
        }
#endif
        m_pageCombo->addItem(title, page);
    }

    m_noResultsState = new EmptyState(u"search"_s);
    connect(m_noResultsState->addButton({}, tr("Clear filter")), &QPushButton::clicked, m_searchEdit, [this]
    {
        m_searchEdit->clear();
        m_searchEdit->setFocus();
    });
    m_ui->tabOption->addWidget(m_noResultsState);

    auto *layout = new QVBoxLayout(m_navigation);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(backButton);
    layout->addWidget(m_searchEdit);
    layout->addWidget(m_pageList, 1);

    connect(m_pageList, &QListWidget::currentRowChanged, this, [this](const int row)
    {
        if (row >= 0)
            setCurrentPage(row);
    });
    connect(m_pageCombo, &QComboBox::activated, this, [this](const int index)
    {
        setCurrentPage(m_pageCombo->itemData(index).toInt());
    });
}

void OptionsDialog::loadBehaviorTabOptions()
{
    const auto *pref = Preferences::instance();
    const auto *session = BitTorrent::Session::instance();

    initializeLanguageCombo();
    setLocale(pref->getLocale());

    initializeStyleCombo();
    initializeColorSchemeOptions();

    m_ui->checkUseCustomTheme->setChecked(Preferences::instance()->useCustomUITheme());
    m_ui->customThemeFilePath->setSelectedPath(Preferences::instance()->customUIThemePath());
    m_ui->customThemeFilePath->setMode(FileSystemPathEdit::Mode::FileOpen);
    m_ui->customThemeFilePath->setDialogCaption(tr("Select qBittorrent UI Theme file"));
    m_ui->customThemeFilePath->setFileNameFilter(tr("qBittorrent UI Theme file (*.qbtheme config.json)"));
#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    m_ui->checkUseSystemIcon->setChecked(pref->useSystemIcons());
#else
    m_ui->rowUseSystemIcon->setAvailable(false);
#endif

    m_ui->confirmDeletion->setChecked(pref->confirmTorrentDeletion());
    m_ui->checkAltRowColors->setChecked(pref->useAlternatingRowColors());
    m_ui->checkUseTorrentStatesColors->setChecked(pref->useTorrentStatesColors());
    m_ui->checkProgressBarFollowsTextColor->setChecked(pref->getProgressBarFollowsTextColor());
    m_ui->checkProgressBarFollowsTextColor->setEnabled(m_ui->checkUseTorrentStatesColors->isChecked());
    m_ui->checkHideZero->setChecked(pref->getHideZeroValues());
    m_ui->comboHideZero->setCurrentIndex(pref->getHideZeroComboValues());
    m_ui->comboHideZero->setEnabled(m_ui->checkHideZero->isChecked());

    m_ui->actionTorrentDlOnDblClBox->setItemData(0, SHOW_DETAILS);
    m_ui->actionTorrentDlOnDblClBox->setItemData(1, TOGGLE_STOP);
    m_ui->actionTorrentDlOnDblClBox->setItemData(2, OPEN_DEST);
    m_ui->actionTorrentDlOnDblClBox->setItemData(3, PREVIEW_FILE);
    m_ui->actionTorrentDlOnDblClBox->setItemData(4, SHOW_OPTIONS);
    m_ui->actionTorrentDlOnDblClBox->setItemData(5, NO_ACTION);
    int actionDownloading = pref->getActionOnDblClOnTorrentDl();
    if ((actionDownloading < 0) || (actionDownloading >= m_ui->actionTorrentDlOnDblClBox->count()))
        actionDownloading = SHOW_DETAILS;
    m_ui->actionTorrentDlOnDblClBox->setCurrentIndex(m_ui->actionTorrentDlOnDblClBox->findData(actionDownloading));

    m_ui->actionTorrentFnOnDblClBox->setItemData(0, SHOW_DETAILS);
    m_ui->actionTorrentFnOnDblClBox->setItemData(1, TOGGLE_STOP);
    m_ui->actionTorrentFnOnDblClBox->setItemData(2, OPEN_DEST);
    m_ui->actionTorrentFnOnDblClBox->setItemData(3, PREVIEW_FILE);
    m_ui->actionTorrentFnOnDblClBox->setItemData(4, SHOW_OPTIONS);
    m_ui->actionTorrentFnOnDblClBox->setItemData(5, NO_ACTION);
    int actionSeeding = pref->getActionOnDblClOnTorrentFn();
    if ((actionSeeding < 0) || (actionSeeding >= m_ui->actionTorrentFnOnDblClBox->count()))
        actionSeeding = SHOW_DETAILS;
    m_ui->actionTorrentFnOnDblClBox->setCurrentIndex(m_ui->actionTorrentFnOnDblClBox->findData(actionSeeding));

    m_ui->checkBoxHideZeroStatusFilters->setChecked(pref->getHideZeroStatusFilters());
    m_ui->checkBoxUseSeparateTrackerStatusFilter->setChecked(pref->useSeparateTrackerStatusFilter());

    m_ui->checkTorrentContentDrag->setChecked(pref->isTorrentContentDragEnabled());

#ifdef Q_OS_WIN
    m_ui->checkStartup->setChecked(pref->WinStartup());
#else
    m_ui->rowStartup->setAvailable(false);
#endif

    m_ui->checkShowSplash->setChecked(!pref->isSplashScreenDisabled());

    m_ui->windowStateComboBox->addItem(tr("Normal"), QVariant::fromValue(WindowState::Normal));
    m_ui->windowStateComboBox->addItem(tr("Minimized"), QVariant::fromValue(WindowState::Minimized));
#ifndef Q_OS_MACOS
    m_ui->windowStateComboBox->addItem(tr("Hidden"), QVariant::fromValue(WindowState::Hidden));
#endif
    m_ui->windowStateComboBox->setCurrentIndex(m_ui->windowStateComboBox->findData(QVariant::fromValue(app()->startUpWindowState())));

    m_ui->checkProgramExitConfirm->setChecked(pref->confirmOnExit());
    m_ui->checkProgramAutoExitConfirm->setChecked(!pref->dontConfirmAutoExit());

#ifdef Q_OS_MACOS
    for (SettingRow *row : {m_ui->rowShowSystray, m_ui->rowMinimizeToSysTray, m_ui->rowCloseToSystray, m_ui->rowTrayIcon})
        row->setAvailable(false);
#else
    // Disable systray integration if it is not supported by the system
    const bool isTrayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    m_ui->checkShowSystray->setEnabled(isTrayAvailable);
    m_ui->labelSystrayUnavailable->setText(tr("Disabled due to failed to detect system tray presence"));
    m_ui->labelSystrayUnavailable->setVisible(!isTrayAvailable);
    m_ui->checkShowSystray->setChecked(pref->systemTrayEnabled());
    m_ui->checkMinimizeToSysTray->setChecked(pref->minimizeToTray());
    m_ui->checkCloseToSystray->setChecked(pref->closeToTray());
    m_ui->comboTrayIcon->setCurrentIndex(static_cast<int>(UIThemeManager::instance()->trayIconStyle()));
#endif

#if defined(Q_OS_WIN)
    connect(m_ui->buttonOpenDefaultApps, &QPushButton::clicked, this, [](bool)
    {
        const Path explorer = Utils::OS::windowsSystemPath().parentPath() / Path(u"explorer.exe"_s);
        QProcess::startDetached(explorer.data(), {u"ms-settings:defaultapps"_s});
    });
#elif defined(Q_OS_MACOS)
    m_ui->checkAssociateTorrents->setChecked(MacUtils::isTorrentFileAssocSet());
    m_ui->checkAssociateTorrents->setEnabled(!m_ui->checkAssociateTorrents->isChecked());
    m_ui->checkAssociateMagnetLinks->setChecked(MacUtils::isMagnetLinkAssocSet());
    m_ui->checkAssociateMagnetLinks->setEnabled(!m_ui->checkAssociateMagnetLinks->isChecked());
    m_ui->rowDefaultApps->setAvailable(false);
#else
    m_ui->sectionFileAssociation->setAvailable(false);
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    m_ui->checkProgramUpdates->setChecked(pref->isUpdateCheckEnabled());
#else
    m_ui->rowProgramUpdates->setAvailable(false);
#endif

    m_ui->checkPreventFromSuspendWhenDownloading->setChecked(pref->preventFromSuspendWhenDownloading());
    m_ui->checkPreventFromSuspendWhenSeeding->setChecked(pref->preventFromSuspendWhenSeeding());

    m_ui->textFileLogPath->setDialogCaption(tr("Choose a save directory"));
    m_ui->textFileLogPath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->textFileLogPath->setSelectedPath(app()->fileLoggerPath());
    m_ui->textFileLogPath->setBasePath(specialFolderLocation(SpecialFolder::Data));
    const bool fileLogBackup = app()->isFileLoggerBackup();
    m_ui->checkFileLogBackup->setChecked(fileLogBackup);
    m_ui->spinFileLogSize->setEnabled(fileLogBackup);
    const bool fileLogDelete = app()->isFileLoggerDeleteOld();
    m_ui->checkFileLogDelete->setChecked(fileLogDelete);
    m_ui->spinFileLogAge->setEnabled(fileLogDelete);
    m_ui->comboFileLogAgeType->setEnabled(fileLogDelete);
    m_ui->spinFileLogSize->setValue(app()->fileLoggerMaxSize() / 1024);
    m_ui->spinFileLogAge->setValue(app()->fileLoggerAge());
    m_ui->comboFileLogAgeType->setCurrentIndex(app()->fileLoggerAgeType());
    m_ui->checkFileLog->setChecked(app()->isFileLoggerEnabled());

    m_ui->checkBoxFreeDiskSpaceStatusBar->setChecked(pref->isStatusbarFreeDiskSpaceDisplayed());
    m_ui->checkBoxExternalIPStatusBar->setChecked(pref->isStatusbarExternalIPDisplayed());
    m_ui->checkBoxPerformanceWarning->setChecked(session->isPerformanceWarningEnabled());

    m_ui->buttonCustomizeUITheme->setEnabled(!m_ui->checkUseCustomTheme->isChecked());
    connect(m_ui->checkUseCustomTheme, &QAbstractButton::toggled, this, [this]
    {
        m_ui->buttonCustomizeUITheme->setEnabled(!m_ui->checkUseCustomTheme->isChecked());
    });
    connect(m_ui->buttonCustomizeUITheme, &QPushButton::clicked, this, [this]
    {
        auto *dialog = new UIThemeDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    });

    connect(m_ui->checkUseTorrentStatesColors, &QAbstractButton::toggled, m_ui->checkProgressBarFollowsTextColor, &QWidget::setEnabled);
    connect(m_ui->checkHideZero, &QAbstractButton::toggled, m_ui->comboHideZero, &QWidget::setEnabled);

#ifdef Q_OS_WIN
    m_ui->rowAssociateTorrents->setAvailable(false);
    m_ui->rowAssociateMagnetLinks->setAvailable(false);
#endif

#ifdef Q_OS_MACOS
    m_ui->checkShowSpeedInDock->setChecked(pref->isSpeedInDockEnabled());
    m_ui->checkShowMenuBarIcon->setChecked(pref->isMacOSMenuBarIconEnabled());
#else
    m_ui->sectionMacOS->setAvailable(false);
#endif

    // Both rows lost the title of their old group
    for (QLabel *label : {m_ui->labelDoubleClickDownloading, m_ui->labelDoubleClickCompleted})
        label->setText(tr("Action on double-click") + u": " + label->text());

    addDependency(m_ui->checkUseCustomTheme, {m_ui->rowCustomTheme});
    addDependency(m_ui->checkShowSystray, {m_ui->rowMinimizeToSysTray, m_ui->rowCloseToSystray, m_ui->rowTrayIcon});
    addDependency(m_ui->checkFileLog, {m_ui->rowFileLogPath, m_ui->rowFileLogBackup, m_ui->rowFileLogDelete});

#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)) && !defined(QBT_USES_DBUS)
    m_ui->checkPreventFromSuspendWhenDownloading->setDisabled(true);
    m_ui->checkPreventFromSuspendWhenSeeding->setDisabled(true);
#endif

    connect(m_ui->checkFileLogBackup, &QAbstractButton::toggled, m_ui->spinFileLogSize, &QWidget::setEnabled);
    connect(m_ui->checkFileLogDelete, &QAbstractButton::toggled, m_ui->comboFileLogAgeType, &QWidget::setEnabled);
    connect(m_ui->checkFileLogDelete, &QAbstractButton::toggled, m_ui->spinFileLogAge, &QWidget::setEnabled);
}

void OptionsDialog::saveBehaviorTabOptions() const
{
    auto *pref = Preferences::instance();
    auto *session = BitTorrent::Session::instance();

    // Load the translation
    if (const QString locale = getLocale(); locale != pref->getLocale())
    {
        pref->setLocale(locale);
        app()->loadTranslation(locale);
    }

    pref->setStyle(m_ui->comboStyle->currentData().toString());

    UIThemeManager::instance()->setColorScheme(m_ui->comboColorScheme->currentData().value<ColorScheme>());

#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    pref->useSystemIcons(m_ui->checkUseSystemIcon->isChecked());
#endif
    pref->setUseCustomUITheme(m_ui->checkUseCustomTheme->isChecked());
    pref->setCustomUIThemePath(Path(validValue(m_ui->customThemeFilePath).toString()));

    pref->setConfirmTorrentDeletion(m_ui->confirmDeletion->isChecked());
    pref->setAlternatingRowColors(m_ui->checkAltRowColors->isChecked());
    pref->setUseTorrentStatesColors(m_ui->checkUseTorrentStatesColors->isChecked());
    pref->setProgressBarFollowsTextColor(m_ui->checkProgressBarFollowsTextColor->isChecked());
    pref->setHideZeroValues(m_ui->checkHideZero->isChecked());
    pref->setHideZeroComboValues(m_ui->comboHideZero->currentIndex());

    pref->setActionOnDblClOnTorrentDl(m_ui->actionTorrentDlOnDblClBox->currentData().toInt());
    pref->setActionOnDblClOnTorrentFn(m_ui->actionTorrentFnOnDblClBox->currentData().toInt());

    pref->setHideZeroStatusFilters(m_ui->checkBoxHideZeroStatusFilters->isChecked());
    pref->setUseSeparateTrackerStatusFilter(m_ui->checkBoxUseSeparateTrackerStatusFilter->isChecked());

    pref->setTorrentContentDragEnabled(m_ui->checkTorrentContentDrag->isChecked());

    pref->setSplashScreenDisabled(isSplashScreenDisabled());
    pref->setConfirmOnExit(m_ui->checkProgramExitConfirm->isChecked());
    pref->setDontConfirmAutoExit(!m_ui->checkProgramAutoExitConfirm->isChecked());

#ifdef Q_OS_WIN
    pref->setWinStartup(WinStartup());
#endif

#ifndef Q_OS_MACOS
    pref->setSystemTrayEnabled(m_ui->checkShowSystray->isChecked());
    UIThemeManager::instance()->setTrayIconStyle(TrayIconStyle(m_ui->comboTrayIcon->currentIndex()));
    pref->setCloseToTray(m_ui->checkCloseToSystray->isChecked());
    pref->setMinimizeToTray(m_ui->checkMinimizeToSysTray->isChecked());
#endif

#ifdef Q_OS_MACOS
    pref->setSpeedInDockEnabled(m_ui->checkShowSpeedInDock->isChecked());
    pref->setMacOSMenuBarIconEnabled(m_ui->checkShowMenuBarIcon->isChecked());

    if (m_ui->checkAssociateTorrents->isChecked())
    {
        MacUtils::setTorrentFileAssoc();
        m_ui->checkAssociateTorrents->setChecked(MacUtils::isTorrentFileAssocSet());
        m_ui->checkAssociateTorrents->setEnabled(!m_ui->checkAssociateTorrents->isChecked());
    }
    if (m_ui->checkAssociateMagnetLinks->isChecked())
    {
        MacUtils::setMagnetLinkAssoc();
        m_ui->checkAssociateMagnetLinks->setChecked(MacUtils::isMagnetLinkAssocSet());
        m_ui->checkAssociateMagnetLinks->setEnabled(!m_ui->checkAssociateMagnetLinks->isChecked());
    }
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    pref->setUpdateCheckEnabled(m_ui->checkProgramUpdates->isChecked());
#endif

    pref->setPreventFromSuspendWhenDownloading(m_ui->checkPreventFromSuspendWhenDownloading->isChecked());
    pref->setPreventFromSuspendWhenSeeding(m_ui->checkPreventFromSuspendWhenSeeding->isChecked());

    app()->setFileLoggerPath(Path(validValue(m_ui->textFileLogPath).toString()));
    app()->setFileLoggerBackup(m_ui->checkFileLogBackup->isChecked());
    app()->setFileLoggerMaxSize(m_ui->spinFileLogSize->value() * 1024);
    app()->setFileLoggerAge(m_ui->spinFileLogAge->value());
    app()->setFileLoggerAgeType(m_ui->comboFileLogAgeType->currentIndex());
    app()->setFileLoggerDeleteOld(m_ui->checkFileLogDelete->isChecked());
    app()->setFileLoggerEnabled(m_ui->checkFileLog->isChecked());

    app()->setStartUpWindowState(m_ui->windowStateComboBox->currentData().value<WindowState>());

    pref->setStatusbarFreeDiskSpaceDisplayed(m_ui->checkBoxFreeDiskSpaceStatusBar->isChecked());
    pref->setStatusbarExternalIPDisplayed(m_ui->checkBoxExternalIPStatusBar->isChecked());
    session->setPerformanceWarningEnabled(m_ui->checkBoxPerformanceWarning->isChecked());
}

void OptionsDialog::loadDownloadsTabOptions()
{
    const auto *pref = Preferences::instance();
    const auto *session = BitTorrent::Session::instance();

    m_ui->checkAdditionDialog->setChecked(pref->isAddNewTorrentDialogEnabled());
    m_ui->checkAdditionDialogFront->setChecked(pref->isAddNewTorrentDialogTopLevel());

    m_ui->contentLayoutComboBox->setCurrentIndex(static_cast<int>(session->torrentContentLayout()));
    m_ui->checkAddToQueueTop->setChecked(session->isAddTorrentToQueueTop());
    m_ui->checkAddStopped->setChecked(session->isAddTorrentStopped());

    m_ui->stopConditionComboBox->setToolTip(
                u"<html><body><p><b>" + tr("None") + u"</b> - " + tr("No stop condition is set.") + u"</p><p><b>" +
                tr("Metadata received") + u"</b> - " + tr("Torrent will stop after metadata is received.") +
                u" <em>" + tr("Torrents that have metadata initially will be added as stopped.") + u"</em></p><p><b>" +
                tr("Files checked") + u"</b> - " + tr("Torrent will stop after files are initially checked.") +
                u" <em>" + tr("This will also download metadata if it wasn't there initially.") + u"</em></p></body></html>");
    m_ui->stopConditionComboBox->setItemData(0, QVariant::fromValue(BitTorrent::Torrent::StopCondition::None));
    m_ui->stopConditionComboBox->setItemData(1, QVariant::fromValue(BitTorrent::Torrent::StopCondition::MetadataReceived));
    m_ui->stopConditionComboBox->setItemData(2, QVariant::fromValue(BitTorrent::Torrent::StopCondition::FilesChecked));
    m_ui->stopConditionComboBox->setCurrentIndex(m_ui->stopConditionComboBox->findData(QVariant::fromValue(session->torrentStopCondition())));
    m_ui->stopConditionComboBox->setEnabled(!m_ui->checkAddStopped->isChecked());
    updateStopConditionInfo();
    connect(m_ui->stopConditionComboBox, qComboBoxCurrentIndexChanged, this, &ThisType::updateStopConditionInfo);

    m_ui->checkMergeTrackers->setChecked(session->isMergeTrackersEnabled());
    m_ui->checkConfirmMergeTrackers->setEnabled(m_ui->checkAdditionDialog->isChecked());
    m_ui->checkConfirmMergeTrackers->setChecked(m_ui->checkConfirmMergeTrackers->isEnabled() ? pref->confirmMergeTrackers() : false);
    connect(m_ui->checkAdditionDialog, &QAbstractButton::toggled, this, [this, pref]
    {
        m_ui->checkConfirmMergeTrackers->setEnabled(m_ui->checkAdditionDialog->isChecked());
        m_ui->checkConfirmMergeTrackers->setChecked(m_ui->checkConfirmMergeTrackers->isEnabled() ? pref->confirmMergeTrackers() : false);
    });

    m_ui->backupDirCheckBox->setChecked(session->isTorrentFileBackupEnabled());
    m_ui->backupDirPathEdit->setDialogCaption(tr("Choose backup directory"));
    m_ui->backupDirPathEdit->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->backupDirPathEdit->setBasePath(specialFolderLocation(SpecialFolder::Data));
    m_ui->backupDirPathEdit->setSelectedPath(session->torrentBackupDirectory());
    m_ui->backupDirPathEdit->setEnabled(m_ui->backupDirCheckBox->isChecked());
    m_ui->finishedBackupDirCheckBox->setChecked(session->isFinishedTorrentBackupDirectoryEnabled());
    m_ui->finishedBackupDirPathEdit->setDialogCaption(tr("Choose backup directory"));
    m_ui->finishedBackupDirPathEdit->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->finishedBackupDirPathEdit->setBasePath(specialFolderLocation(SpecialFolder::Data));
    m_ui->finishedBackupDirPathEdit->setSelectedPath(session->finishedTorrentBackupDirectory());
    m_ui->finishedBackupDirPathEdit->setEnabled(m_ui->finishedBackupDirCheckBox->isChecked());
    m_ui->removeBackupTorrentFileCheckBox->setChecked(session->removeTorrentFileBackup());

    const TorrentFileGuard::AutoDeleteMode autoDeleteMode = TorrentFileGuard::autoDeleteMode();
    m_ui->deleteTorrentBox->setChecked(autoDeleteMode != TorrentFileGuard::Never);
    m_ui->deleteCancelledTorrentBox->setChecked(autoDeleteMode == TorrentFileGuard::Always);
    m_ui->deleteTorrentWarningLabel->setToolTip(u"<html><body><p>" +
        tr("By enabling these options, you can <strong>irrevocably lose</strong> your .torrent files!") +
        u"</p><p>" +
        tr("When these options are enabled, qBittorrent will <strong>delete</strong> .torrent files "
        "after they were successfully (the first option) or not (the second option) added to its "
        "download queue. This will be applied <strong>not only</strong> to the files opened via "
        "&ldquo;Add torrent&rdquo; menu action but to those opened via <strong>file type association</strong> as well") +
        u"</p><p>" +
        tr("If you enable the second option (&ldquo;Also when addition is cancelled&rdquo;) the "
        ".torrent file <strong>will be deleted</strong> even if you press &ldquo;<strong>Cancel</strong>&rdquo; in "
        "the &ldquo;Add torrent&rdquo; dialog") +
        u"</p></body></html>");

    m_ui->checkPreallocateAll->setChecked(session->isPreallocationEnabled());
    m_ui->checkAppendqB->setChecked(session->isAppendExtensionEnabled());
    m_ui->checkUnwantedFolder->setChecked(session->isUnwantedFolderEnabled());
    m_ui->checkRecursiveDownload->setChecked(pref->isRecursiveDownloadEnabled());

    m_ui->comboSavingMode->setCurrentIndex(!session->isAutoTMMDisabledByDefault());
    m_ui->comboTorrentCategoryChanged->setCurrentIndex(session->isDisableAutoTMMWhenCategoryChanged());
    m_ui->comboCategoryChanged->setCurrentIndex(session->isDisableAutoTMMWhenCategorySavePathChanged());
    m_ui->comboCategoryDefaultPathChanged->setCurrentIndex(session->isDisableAutoTMMWhenDefaultSavePathChanged());

    m_ui->checkUseCategoryPaths->setChecked(session->useCategoryPathsInManualMode());

    m_ui->textSavePath->setDialogCaption(tr("Choose a save directory"));
    m_ui->textSavePath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->textSavePath->setSelectedPath(session->savePath());

    m_ui->checkUseDownloadPath->setChecked(session->isDownloadPathEnabled());
    m_ui->textDownloadPath->setDialogCaption(tr("Choose a save directory"));
    m_ui->textDownloadPath->setEnabled(m_ui->checkUseDownloadPath->isChecked());
    m_ui->textDownloadPath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->textDownloadPath->setSelectedPath(session->downloadPath());

    m_watchedFoldersModel = new WatchedFoldersModel(TorrentFilesWatcher::instance(), this);
    updateWatchedFolderRows();
    connect(m_watchedFoldersModel, &QAbstractItemModel::rowsInserted, this, &ThisType::updateWatchedFolderRows, Qt::QueuedConnection);
    connect(m_watchedFoldersModel, &QAbstractItemModel::rowsRemoved, this, &ThisType::updateWatchedFolderRows, Qt::QueuedConnection);

    m_ui->groupExcludedFileNames->setChecked(session->isExcludedFileNamesEnabled());
    m_ui->textExcludedFileNames->setPlainText(session->excludedFileNames().join(u'\n'));
    m_ui->checkExcludeFilesWithoutExtension->setChecked(session->isExcludeFilesWithoutExtensionEnabled());

    m_ui->groupBoxRunOnAdded->setChecked(pref->isAutoRunOnTorrentAddedEnabled());
    m_ui->groupBoxRunOnFinished->setChecked(pref->isAutoRunOnTorrentFinishedEnabled());
    m_ui->lineEditRunOnAdded->setText(pref->getAutoRunOnTorrentAddedProgram());
    m_ui->lineEditRunOnFinished->setText(pref->getAutoRunOnTorrentFinishedProgram());
#if defined(Q_OS_WIN)
    m_ui->autoRunConsole->setChecked(pref->isAutoRunConsoleEnabled());
#else
    m_ui->rowAutoRunConsole->setAvailable(false);
#endif
    const auto autoRunStr = u"%1\n    %2\n    %3\n    %4\n    %5\n    %6\n    %7\n    %8\n    %9\n    %10\n    %11\n    %12\n    %13\n    %14\n%15"_s
        .arg(tr("Supported parameters (case sensitive):")
            , tr("%N: Torrent name")
            , tr("%L: Category")
            , tr("%G: Tags (separated by comma)")
            , tr("%F: Content path (same as root path for multifile torrent)")
            , tr("%R: Root path (first torrent subdirectory path)")
            , tr("%D: Save path")
            , tr("%C: Number of files")
            , tr("%Z: Torrent size (bytes)"))
        .arg(tr("%T: Current tracker")
            , tr("%I: Info hash v1 (or '-' if unavailable)")
            , tr("%J: Info hash v2 (or '-' if unavailable)")
            , tr("%K: Torrent ID (either sha-1 info hash for v1 torrent or truncated sha-256 info hash for v2/hybrid torrent)")
            , tr("%M: Comment")
            , tr("Tip: Encapsulate parameter with quotation marks to avoid text being cut off at whitespace (e.g., \"%N\")"));
    const QString parameters = u"%1 %N, %L, %G, %F, %R, %D, %C, %Z, %T, %I, %J, %K, %M"_s.replace(u"%1"_s, tr("Supported parameters (case sensitive):"));
    for (QLabel *label : {m_ui->labelAutoRunParamAdded, m_ui->labelAutoRunParamFinished})
    {
        label->setText(parameters);
        label->setToolTip(autoRunStr);
    }
    m_ui->lineEditRunOnAdded->setToolTip(autoRunStr);
    m_ui->lineEditRunOnFinished->setToolTip(autoRunStr);

    connect(m_ui->checkAddStopped, &QAbstractButton::toggled, this, [this](const bool checked)
    {
        m_ui->stopConditionComboBox->setEnabled(!checked);
    });

    connect(m_ui->backupDirCheckBox, &QAbstractButton::toggled, m_ui->backupDirPathEdit, &QWidget::setEnabled);
    connect(m_ui->finishedBackupDirCheckBox, &QAbstractButton::toggled, m_ui->finishedBackupDirPathEdit, &QWidget::setEnabled);

    connect(m_ui->checkUseDownloadPath, &QAbstractButton::toggled, m_ui->textDownloadPath, &QWidget::setEnabled);

    addDependency(m_ui->checkAdditionDialog, {m_ui->rowAdditionDialogFront});
    addDependency(m_ui->deleteTorrentBox, {m_ui->rowDeleteCancelledTorrent});
    addDependency(m_ui->groupExcludedFileNames, {m_ui->rowExcludedFileNames, m_ui->rowExcludeFilesWithoutExtension});
    addDependency(m_ui->groupBoxRunOnAdded, {m_ui->rowRunOnAdded});
    addDependency(m_ui->groupBoxRunOnFinished, {m_ui->rowRunOnFinished});
}

void OptionsDialog::saveDownloadsTabOptions() const
{
    auto *pref = Preferences::instance();
    auto *session = BitTorrent::Session::instance();

    pref->setAddNewTorrentDialogEnabled(useAdditionDialog());
    pref->setAddNewTorrentDialogTopLevel(m_ui->checkAdditionDialogFront->isChecked());

    session->setTorrentContentLayout(static_cast<BitTorrent::TorrentContentLayout>(m_ui->contentLayoutComboBox->currentIndex()));

    session->setAddTorrentToQueueTop(m_ui->checkAddToQueueTop->isChecked());
    session->setAddTorrentStopped(addTorrentsStopped());
    session->setTorrentStopCondition(m_ui->stopConditionComboBox->currentData().value<BitTorrent::Torrent::StopCondition>());

    session->setTorrentFileBackupEnabled(m_ui->backupDirCheckBox->isChecked());
    session->setTorrentBackupDirectory(Path(validValue(m_ui->backupDirPathEdit).toString()));
    session->setFinishedTorrentBackupDirectoryEnabled(m_ui->finishedBackupDirCheckBox->isChecked());
    session->setFinishedTorrentBackupDirectory(Path(validValue(m_ui->finishedBackupDirPathEdit).toString()));
    session->setRemoveTorrentFileBackup(m_ui->removeBackupTorrentFileCheckBox->isChecked());

    TorrentFileGuard::setAutoDeleteMode(!m_ui->deleteTorrentBox->isChecked() ? TorrentFileGuard::Never
            : !m_ui->deleteCancelledTorrentBox->isChecked() ? TorrentFileGuard::IfAdded
            : TorrentFileGuard::Always);

    session->setMergeTrackersEnabled(m_ui->checkMergeTrackers->isChecked());
    if (m_ui->checkConfirmMergeTrackers->isEnabled())
        pref->setConfirmMergeTrackers(m_ui->checkConfirmMergeTrackers->isChecked());

    session->setPreallocationEnabled(preAllocateAllFiles());
    session->setAppendExtensionEnabled(m_ui->checkAppendqB->isChecked());
    session->setUnwantedFolderEnabled(m_ui->checkUnwantedFolder->isChecked());
    pref->setRecursiveDownloadEnabled(m_ui->checkRecursiveDownload->isChecked());

    session->setAutoTMMDisabledByDefault(m_ui->comboSavingMode->currentIndex() == 0);
    session->setDisableAutoTMMWhenCategoryChanged(m_ui->comboTorrentCategoryChanged->currentIndex() == 1);
    session->setDisableAutoTMMWhenCategorySavePathChanged(m_ui->comboCategoryChanged->currentIndex() == 1);
    session->setDisableAutoTMMWhenDefaultSavePathChanged(m_ui->comboCategoryDefaultPathChanged->currentIndex() == 1);

    session->setUseCategoryPathsInManualMode(m_ui->checkUseCategoryPaths->isChecked());

    session->setSavePath(Path(validValue(m_ui->textSavePath).toString()));
    session->setDownloadPathEnabled(m_ui->checkUseDownloadPath->isChecked());
    session->setDownloadPath(Path(validValue(m_ui->textDownloadPath).toString()));

    session->setExcludedFileNamesEnabled(m_ui->groupExcludedFileNames->isChecked());
    session->setExcludedFileNames(m_ui->textExcludedFileNames->toPlainText().split(u'\n', Qt::SkipEmptyParts));
    session->setExcludeFilesWithoutExtensionEnabled(m_ui->checkExcludeFilesWithoutExtension->isChecked());

    pref->setAutoRunOnTorrentAddedEnabled(m_ui->groupBoxRunOnAdded->isChecked());
    pref->setAutoRunOnTorrentAddedProgram(m_ui->lineEditRunOnAdded->text().trimmed());
    pref->setAutoRunOnTorrentFinishedEnabled(m_ui->groupBoxRunOnFinished->isChecked());
    pref->setAutoRunOnTorrentFinishedProgram(m_ui->lineEditRunOnFinished->text().trimmed());
#if defined(Q_OS_WIN)
    pref->setAutoRunConsoleEnabled(m_ui->autoRunConsole->isChecked());
#endif
}

void OptionsDialog::loadNotificationsTabOptions()
{
    const auto *pref = Preferences::instance();

    // The settings of the desktop notifications are part of the advanced settings
    auto *pageLayout = static_cast<QVBoxLayout *>(m_ui->tabNotificationsPage->widget()->layout());
    pageLayout->insertWidget(pageLayout->indexOf(m_ui->sectionMail), m_advancedSettings->notificationsSection());

    m_ui->groupMailNotification->setChecked(pref->isMailNotificationEnabled());
    m_ui->senderEmailTxt->setText(pref->getMailNotificationSender());
    m_ui->senderEmailTxt->setToolTip(tr("Provide the sending email address."));
    m_ui->lineEditDestEmail->setText(pref->getMailNotificationEmail());
    m_ui->lineEditDestEmail->setToolTip(tr("Provide the recipient email address or addresses.")
        + u"\n\n"
        + tr("Separate multiple emails with a semicolon.")
        + u"\n"
        + tr("Separate multiple email addresses within each email with a comma.")
        + u"\n\n"
        + tr("Example:")
        + u"\n"
        + tr("a@x.com;b@y.com,c@z.com - send two emails: the first to just a@x.com, the second to both b@y.com and c@z.com")
        + u"\n\n"
        + tr("Note: b@y.com & c@z.com will both see each other's email addresses, whereas a@x.com will not see them nor be seen."));
    m_ui->lineEditSMTPServer->setText(pref->getMailNotificationSMTP());
    m_ui->lineEditSMTPServer->setToolTip(tr("Provide the SMTP server address for sending email notifications.")
        + u"\n\n"
        + tr("The server address can be entered either as a DNS name or an IP address (DNS name recommended).")
        + u"\n"
        + tr("To manually specify the server port, add a colon and then the port number to the end.")
        + u"\n\n"
        + tr("Example:")
        + u"\n"
        + tr("smtp.example.com:465 - connect to server smtp.example.com on port 465"));
    m_ui->comboSMTPEncryption->setToolTip(u"<html><body>"
        + u"<p>%1</p>"_s.arg(tr("Select the encryption type used when sending SMTP emails"))
        + u"<p>"
        + u"<b>%1</b>: %2<br>"_s.arg(tr("None"), tr("no encryption used when sending emails"))
        + u"<b>%1</b> <em>[%2] : [%3]</em>"_s.arg(tr("(last choice if no other option)"), tr("Default port"), QString::number(Net::SMTP_DEFAULT_PORT))
        + u"</p>"
        + u"<p>"
        + u"<b>%1</b>: %2<br>"_s.arg(tr("STARTTLS"), tr("use STARTTLS encryption when sending emails"))
        + u"<b>%1</b> <em>[%2] : [%3]</em>"_s.arg(tr("(alternative choice if supported)"), tr("Default port"), QString::number(Net::SMTP_DEFAULT_PORT_STARTTLS))
        + u"</p>"
        + u"<p>"
        + u"<b>%1</b>: %2<br>"_s.arg(tr("SMTPS"), tr("use SMTPS encryption when sending emails"))
        + u"<b>%1</b> <em>[%2] : [%3]</em>"_s.arg(tr("(best choice if supported)"), tr("Default port"), QString::number(Net::SMTP_DEFAULT_PORT_SSL))
        + u"</p>"
        + u"</body></html>");
    m_ui->comboSMTPEncryption->addItem(tr("None"), QVariant::fromValue(Net::SMTPEncryptionType::None));
    m_ui->comboSMTPEncryption->addItem(tr("STARTTLS"), QVariant::fromValue(Net::SMTPEncryptionType::STARTTLS));
    m_ui->comboSMTPEncryption->addItem(tr("SMTPS"), QVariant::fromValue(Net::SMTPEncryptionType::SMTPS));
    m_ui->comboSMTPEncryption->setCurrentIndex(m_ui->comboSMTPEncryption->findData(QVariant::fromValue(pref->getMailNotificationSMTPEncryptionType())));
    changeSMTPEncryptionPortInfoLabel();
    m_ui->groupMailNotifAuth->setChecked(pref->getMailNotificationSMTPAuth());
    m_ui->mailNotifUsername->setText(pref->getMailNotificationSMTPUsername());

    m_ui->labelDestEmailInfo->setText(tr("Separate multiple emails with a semicolon."));

    m_mailErrorBanner = new Banner(Banner::Type::Error);
    m_mailErrorBanner->hide();
    m_ui->sectionMail->layout()->addWidget(m_mailErrorBanner);
    connect(Logger::instance(), &Logger::newProblem, this, [this](const Log::Problem &problem)
    {
        if (problem.type == Log::ProblemType::EmailFailed)
        {
            m_mailErrorBanner->setText(tr("The email was not sent. %1").arg(problem.reason));
            m_mailErrorBanner->show();
        }
    });

    connect(m_ui->comboSMTPEncryption, qComboBoxCurrentIndexChanged, this, &ThisType::changeSMTPEncryptionPortInfoLabel);
    connect(m_ui->sendTestEmail, &QPushButton::clicked, this, &ThisType::sendTestEmail);

    addDependency(m_ui->groupMailNotification, otherRows(m_ui->cardMail, m_ui->groupMailNotification));
    addDependency(m_ui->groupMailNotifAuth, {rowOf(m_ui->mailNotifUsername), rowOf(m_ui->mailNotifPassword)});
}

void OptionsDialog::saveNotificationsTabOptions() const
{
    auto *pref = Preferences::instance();

    pref->setMailNotificationEnabled(m_ui->groupMailNotification->isChecked());
    pref->setMailNotificationSender(m_ui->senderEmailTxt->text());
    pref->setMailNotificationEmail(m_ui->lineEditDestEmail->text());
    pref->setMailNotificationSMTP(m_ui->lineEditSMTPServer->text());
    pref->setMailNotificationSMTPEncryptionType(m_ui->comboSMTPEncryption->currentData().value<Net::SMTPEncryptionType>());
    pref->setMailNotificationSMTPAuth(m_ui->groupMailNotifAuth->isChecked());
    pref->setMailNotificationSMTPUsername(m_ui->mailNotifUsername->text());
    if (const QString password = m_ui->mailNotifPassword->text(); !password.isEmpty())
        pref->setMailNotificationSMTPPassword(password);
}

void OptionsDialog::sendTestEmail()
{
    // The email uses the saved settings
    saveChanges();
    m_mailErrorBanner->hide();

    if (m_ui->lineEditDestEmail->text().trimmed().isEmpty())
    {
        m_mailErrorBanner->setText(tr("The email was not sent. %1").arg(tr("Enter an address in “To” first.")));
        m_mailErrorBanner->show();
        m_ui->lineEditDestEmail->setFocus();
        return;
    }

    app()->sendTestEmail();
    Toast::show(window(), Toast::Type::Info, tr("Attempted to send test email.\nCheck your inbox to confirm success.\nCheck the Execution Log for errors."));
}

void OptionsDialog::loadConnectionTabOptions()
{
    const auto *session = BitTorrent::Session::instance();

    m_ui->comboProtocol->setCurrentIndex(static_cast<int>(session->btProtocol()));
    m_ui->spinPort->setValue(session->port());
    m_ui->checkUPnP->setChecked(Net::PortForwarder::instance()->isEnabled());

    // The smallest value means that there is no limit
    m_ui->spinMaxConnec->setMinimum(1);
    m_ui->spinMaxConnecPerTorrent->setMinimum(1);
    const auto loadLimit = [](QSpinBox *spinBox, const int value)
    {
        spinBox->setSpecialValueText(C_INFINITY);
        spinBox->setValue((value > 0) ? value : spinBox->minimum());
    };
    loadLimit(m_ui->spinMaxConnec, session->maxConnections());
    loadLimit(m_ui->spinMaxConnecPerTorrent, session->maxConnectionsPerTorrent());
    loadLimit(m_ui->spinMaxUploads, session->maxUploads());
    loadLimit(m_ui->spinMaxUploadsPerTorrent, session->maxUploadsPerTorrent());

#if defined(QBT_USES_LIBTORRENT2) && TORRENT_USE_I2P
    m_ui->textI2PHost->setText(session->I2PAddress());
    m_ui->spinI2PPort->setValue(session->I2PPort());
    m_ui->checkI2PMixed->setChecked(session->I2PMixedMode());
    m_ui->groupI2P->setChecked(session->isI2PEnabled());
#if LIBTORRENT_VERSION_NUM >= 20100
    m_ui->checkI2PPeX->setChecked(session->isI2PPeXEnabled());
#else
    m_ui->rowI2PPeX->setAvailable(false);
#endif // LIBTORRENT_VERSION_NUM >= 20100
    addDependency(m_ui->groupI2P, {m_ui->rowI2PHost, m_ui->rowI2PPort, m_ui->rowI2PMixed, m_ui->rowI2PPeX});
#else
    m_ui->sectionI2P->setAvailable(false);
#endif

    const auto *proxyConfigManager = Net::ProxyConfigurationManager::instance();
    const Net::ProxyConfiguration proxyConf = proxyConfigManager->proxyConfiguration();

    m_ui->comboProxyType->addItem(tr("(None)"), QVariant::fromValue(Net::ProxyType::None));
    m_ui->comboProxyType->addItem(tr("SOCKS4"), QVariant::fromValue(Net::ProxyType::SOCKS4));
    m_ui->comboProxyType->addItem(tr("SOCKS5"), QVariant::fromValue(Net::ProxyType::SOCKS5));
    m_ui->comboProxyType->addItem(tr("HTTP"), QVariant::fromValue(Net::ProxyType::HTTP));
    m_ui->comboProxyType->setCurrentIndex(m_ui->comboProxyType->findData(QVariant::fromValue(proxyConf.type)));
    adjustProxyOptions();

    m_ui->textProxyIP->setText(proxyConf.ip);
    m_ui->spinProxyPort->setValue(proxyConf.port);
    m_ui->textProxyUsername->setText(proxyConf.username);
    m_ui->checkProxyAuth->setChecked(proxyConf.authEnabled);
    m_ui->checkProxyHostnameLookup->setChecked(proxyConf.hostnameLookupEnabled);

    m_ui->checkProxyPeerConnections->setChecked(session->isProxyPeerConnectionsEnabled());
    m_ui->checkProxyBitTorrent->setChecked(Preferences::instance()->useProxyForBT());
    m_ui->checkProxyRSS->setChecked(Preferences::instance()->useProxyForRSS());
    m_ui->checkProxyMisc->setChecked(Preferences::instance()->useProxyForGeneralPurposes());

    m_ui->checkIPFilter->setChecked(session->isIPFilteringEnabled());
    m_ui->textFilterPath->setDialogCaption(tr("Choose an IP filter file"));
    m_ui->textFilterPath->setEnabled(m_ui->checkIPFilter->isChecked());
    m_ui->textFilterPath->setFileNameFilter(tr("All supported filters") + u" (*.dat *.p2p *.p2b);;.dat (*.dat);;.p2p (*.p2p);;.p2b (*.p2b)");
    m_ui->textFilterPath->setSelectedPath(session->IPFilterFile());

    m_ui->IpFilterRefreshBtn->setIcon(Design::icon(u"refresh"_s, Design::Token::TextPrimary));
    m_ui->IpFilterRefreshBtn->setEnabled(m_ui->checkIPFilter->isChecked());
    m_ui->checkIpFilterTrackers->setChecked(session->isTrackerFilteringEnabled());

    connect(m_ui->comboProxyType, qComboBoxCurrentIndexChanged, this, &ThisType::adjustProxyOptions);

    connect(m_ui->checkProxyBitTorrent, &QAbstractButton::toggled, this, &ThisType::adjustProxyOptions);

    addDependency(m_ui->checkProxyAuth, {rowOf(m_ui->textProxyUsername), rowOf(m_ui->textProxyPassword)});
    addDependency(m_ui->checkProxyBitTorrent, {rowOf(m_ui->checkProxyPeerConnections)});

    connect(m_ui->checkIPFilter, &QAbstractButton::toggled, m_ui->textFilterPath, &QWidget::setEnabled);
    connect(m_ui->checkIPFilter, &QAbstractButton::toggled, m_ui->IpFilterRefreshBtn, &QWidget::setEnabled);
}

void OptionsDialog::saveConnectionTabOptions() const
{
    auto *session = BitTorrent::Session::instance();

    session->setMaxConnections(getMaxConnections());
    session->setMaxConnectionsPerTorrent(getMaxConnectionsPerTorrent());
    session->setMaxUploads(getMaxUploads());
    session->setMaxUploadsPerTorrent(getMaxUploadsPerTorrent());

#if defined(QBT_USES_LIBTORRENT2) && TORRENT_USE_I2P
    session->setI2PEnabled(m_ui->groupI2P->isChecked());
    session->setI2PAddress(m_ui->textI2PHost->text().trimmed());
    session->setI2PPort(m_ui->spinI2PPort->value());
    session->setI2PMixedMode(m_ui->checkI2PMixed->isChecked());
#if LIBTORRENT_VERSION_NUM >= 20100
    session->setI2PPeXEnabled(m_ui->checkI2PPeX->isChecked());
#endif // LIBTORRENT_VERSION_NUM >= 20100
#endif

    // IPFilter
    session->setIPFilteringEnabled(isIPFilteringEnabled());
    session->setTrackerFilteringEnabled(m_ui->checkIpFilterTrackers->isChecked());
    session->setIPFilterFile(Path(validValue(m_ui->textFilterPath).toString()));
}

void OptionsDialog::saveListeningPortOptions() const
{
    auto *session = BitTorrent::Session::instance();

    session->setBTProtocol(static_cast<BitTorrent::BTProtocol>(m_ui->comboProtocol->currentIndex()));
    session->setPort(getPort());
    Net::PortForwarder::instance()->setEnabled(isUPnPEnabled());
}

void OptionsDialog::saveProxyOptions() const
{
    auto *proxyConfigManager = Net::ProxyConfigurationManager::instance();
    Net::ProxyConfiguration proxyConf = proxyConfigManager->proxyConfiguration();
    proxyConf.type = getProxyType();
    proxyConf.ip = getProxyIp();
    proxyConf.port = getProxyPort();
    proxyConf.authEnabled = m_ui->checkProxyAuth->isChecked();
    proxyConf.username = getProxyUsername();
    if (const QString password = getProxyPassword(); !password.isEmpty())
        proxyConf.password = password;
    proxyConf.hostnameLookupEnabled = m_ui->checkProxyHostnameLookup->isChecked();
    proxyConfigManager->setProxyConfiguration(proxyConf);

    Preferences::instance()->setUseProxyForBT(m_ui->checkProxyBitTorrent->isChecked());
    Preferences::instance()->setUseProxyForRSS(m_ui->checkProxyRSS->isChecked());
    Preferences::instance()->setUseProxyForGeneralPurposes(m_ui->checkProxyMisc->isChecked());

    BitTorrent::Session::instance()->setProxyPeerConnectionsEnabled(m_ui->checkProxyPeerConnections->isChecked());
}

void OptionsDialog::loadSpeedTabOptions()
{
    const auto *pref = Preferences::instance();
    const auto *session = BitTorrent::Session::instance();

    m_ui->spinUploadLimit->setValue(session->globalUploadSpeedLimit() / 1024);
    m_ui->spinDownloadLimit->setValue(session->globalDownloadSpeedLimit() / 1024);

    m_ui->spinUploadLimitAlt->setValue(session->altGlobalUploadSpeedLimit() / 1024);
    m_ui->spinDownloadLimitAlt->setValue(session->altGlobalDownloadSpeedLimit() / 1024);

    m_ui->comboBoxScheduleDays->addItems(translatedWeekdayNames());

    m_ui->groupBoxSchedule->setChecked(session->isBandwidthSchedulerEnabled());
    m_ui->timeEditScheduleFrom->setTime(pref->getSchedulerStartTime());
    m_ui->timeEditScheduleTo->setTime(pref->getSchedulerEndTime());
    m_ui->comboBoxScheduleDays->setCurrentIndex(static_cast<int>(pref->getSchedulerDays()));

    m_ui->checkLimituTPConnections->setChecked(session->isUTPRateLimited());
    m_ui->checkLimitTransportOverhead->setChecked(session->includeOverheadInLimits());
    m_ui->checkLimitLocalPeerRate->setChecked(!session->ignoreLimitsOnLAN());

    m_ui->scheduleError->setField(m_ui->timeEditScheduleTo);
    addDependency(m_ui->groupBoxSchedule, {m_ui->rowScheduleFrom, m_ui->rowScheduleTo, m_ui->rowScheduleDays});
}

void OptionsDialog::saveSpeedTabOptions() const
{
    auto *pref = Preferences::instance();
    auto *session = BitTorrent::Session::instance();

    session->setGlobalUploadSpeedLimit(m_ui->spinUploadLimit->value() * 1024);
    session->setGlobalDownloadSpeedLimit(m_ui->spinDownloadLimit->value() * 1024);

    session->setAltGlobalUploadSpeedLimit(m_ui->spinUploadLimitAlt->value() * 1024);
    session->setAltGlobalDownloadSpeedLimit(m_ui->spinDownloadLimitAlt->value() * 1024);

    session->setBandwidthSchedulerEnabled(m_ui->groupBoxSchedule->isChecked());
    pref->setSchedulerStartTime(validValue(m_ui->timeEditScheduleFrom).toTime());
    pref->setSchedulerEndTime(validValue(m_ui->timeEditScheduleTo).toTime());
    pref->setSchedulerDays(static_cast<Scheduler::Days>(m_ui->comboBoxScheduleDays->currentIndex()));

    session->setUTPRateLimited(m_ui->checkLimituTPConnections->isChecked());
    session->setIncludeOverheadInLimits(m_ui->checkLimitTransportOverhead->isChecked());
    session->setIgnoreLimitsOnLAN(!m_ui->checkLimitLocalPeerRate->isChecked());
}

void OptionsDialog::loadBittorrentTabOptions()
{
    const auto *session = BitTorrent::Session::instance();

    m_ui->checkDHT->setChecked(session->isDHTEnabled());
    m_ui->checkPeX->setChecked(session->isPeXEnabled());
    m_ui->checkLSD->setChecked(session->isLSDEnabled());
    m_ui->comboEncryption->setCurrentIndex(session->encryption());
    m_ui->checkAnonymousMode->setChecked(session->isAnonymousModeEnabled());

    m_ui->spinBoxMaxActiveCheckingTorrents->setValue(session->maxActiveCheckingTorrents());

    m_ui->checkEnableQueueing->setChecked(session->isQueueingSystemEnabled());
    m_ui->spinMaxActiveDownloads->setValue(session->maxActiveDownloads());
    m_ui->spinMaxActiveUploads->setValue(session->maxActiveUploads());
    m_ui->spinMaxActiveTorrents->setValue(session->maxActiveTorrents());

    m_ui->checkIgnoreSlowTorrentsForQueueing->setChecked(session->ignoreSlowTorrentsForQueueing());
    m_ui->labelSlowTorrentsInfo->setText(tr("A torrent will be considered slow if its download and upload rates stay below these values for \"Torrent inactivity timer\" seconds"));
    m_ui->spinDownloadRateForSlowTorrents->setValue(session->downloadRateForSlowTorrents());
    m_ui->spinUploadRateForSlowTorrents->setValue(session->uploadRateForSlowTorrents());
    m_ui->spinSlowTorrentsInactivityTimer->setValue(session->slowTorrentsInactivityTimer());

    m_ui->spinMaxRatio->setMaximum(std::numeric_limits<int>::max());

    const BitTorrent::ShareLimits &shareLimits = session->shareLimits();
    if (shareLimits.ratioLimit >= 0.)
    {
        // Enable
        m_ui->checkMaxRatio->setChecked(true);
        m_ui->spinMaxRatio->setEnabled(true);
        m_ui->spinMaxRatio->setValue(shareLimits.ratioLimit);
    }
    else
    {
        // Disable
        m_ui->checkMaxRatio->setChecked(false);
        m_ui->spinMaxRatio->setEnabled(false);
    }
    if (shareLimits.seedingTimeLimit >= 0)
    {
        // Enable
        m_ui->checkMaxSeedingMinutes->setChecked(true);
        m_ui->spinMaxSeedingMinutes->setEnabled(true);
        m_ui->spinMaxSeedingMinutes->setValue(shareLimits.seedingTimeLimit);
    }
    else
    {
        // Disable
        m_ui->checkMaxSeedingMinutes->setChecked(false);
        m_ui->spinMaxSeedingMinutes->setEnabled(false);
    }
    if (shareLimits.inactiveSeedingTimeLimit >= 0)
    {
        // Enable
        m_ui->checkMaxInactiveSeedingMinutes->setChecked(true);
        m_ui->spinMaxInactiveSeedingMinutes->setEnabled(true);
        m_ui->spinMaxInactiveSeedingMinutes->setValue(shareLimits.inactiveSeedingTimeLimit);
    }
    else
    {
        // Disable
        m_ui->checkMaxInactiveSeedingMinutes->setChecked(false);
        m_ui->spinMaxInactiveSeedingMinutes->setEnabled(false);
    }
    m_ui->comboRatioLimitAct->setEnabled((shareLimits.ratioLimit >= 0.) || (shareLimits.seedingTimeLimit >= 0) || (shareLimits.inactiveSeedingTimeLimit >= 0));

    const QHash<BitTorrent::ShareLimitAction, int> actIndex =
    {
        {BitTorrent::ShareLimitAction::Stop, 0},
        {BitTorrent::ShareLimitAction::Remove, 1},
        {BitTorrent::ShareLimitAction::RemoveWithContent, 2},
        {BitTorrent::ShareLimitAction::EnableSuperSeeding, 3}
    };
    m_ui->comboRatioLimitAct->setCurrentIndex(actIndex.value(shareLimits.action));

    m_ui->comboShareLimitsMode->setItemData(0, QVariant::fromValue(BitTorrent::ShareLimitsMode::MatchAny));
    m_ui->comboShareLimitsMode->setItemData(1, QVariant::fromValue(BitTorrent::ShareLimitsMode::MatchAll));
    m_ui->comboShareLimitsMode->setCurrentIndex((shareLimits.mode == BitTorrent::ShareLimitsMode::MatchAll) ? 1 : 0);

    m_ui->checkEnableAddTrackers->setChecked(session->isAddTrackersEnabled());
    m_ui->textTrackers->setPlainText(session->additionalTrackers());

    m_ui->checkAddTrackersFromURL->setChecked(session->isAddTrackersFromURLEnabled());
    m_ui->textTrackersURL->setText(session->additionalTrackersURL());
    m_ui->textTrackersFromURL->setPlainText(session->additionalTrackersFromURL());

    connect(m_ui->checkMaxRatio, &QAbstractButton::toggled, m_ui->spinMaxRatio, &QWidget::setEnabled);
    connect(m_ui->checkMaxRatio, &QAbstractButton::toggled, this, &ThisType::toggleComboRatioLimitAct);
    connect(m_ui->checkMaxSeedingMinutes, &QAbstractButton::toggled, m_ui->spinMaxSeedingMinutes, &QWidget::setEnabled);
    connect(m_ui->checkMaxSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::toggleComboRatioLimitAct);
    connect(m_ui->checkMaxInactiveSeedingMinutes, &QAbstractButton::toggled, m_ui->spinMaxInactiveSeedingMinutes, &QWidget::setEnabled);
    connect(m_ui->checkMaxInactiveSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::toggleComboRatioLimitAct);

    const QList<QWidget *> slowTorrentRows {rowOf(m_ui->spinDownloadRateForSlowTorrents), rowOf(m_ui->spinUploadRateForSlowTorrents), rowOf(m_ui->spinSlowTorrentsInactivityTimer)};
    addDependency(m_ui->checkEnableQueueing, (QList<QWidget *> {rowOf(m_ui->spinMaxActiveDownloads), rowOf(m_ui->spinMaxActiveUploads)
        , rowOf(m_ui->spinMaxActiveTorrents), rowOf(m_ui->checkIgnoreSlowTorrentsForQueueing)} + slowTorrentRows));
    addDependency(m_ui->checkIgnoreSlowTorrentsForQueueing, slowTorrentRows);
    addDependency(m_ui->checkEnableAddTrackers, {m_ui->rowTrackers});
    addDependency(m_ui->checkAddTrackersFromURL, {m_ui->rowTrackersURL, m_ui->rowTrackersFromURL});
}

void OptionsDialog::saveBittorrentTabOptions() const
{
    auto *session = BitTorrent::Session::instance();

    session->setDHTEnabled(isDHTEnabled());
    session->setPeXEnabled(m_ui->checkPeX->isChecked());
    session->setLSDEnabled(isLSDEnabled());
    session->setEncryption(getEncryptionSetting());
    session->setAnonymousModeEnabled(m_ui->checkAnonymousMode->isChecked());

    session->setMaxActiveCheckingTorrents(m_ui->spinBoxMaxActiveCheckingTorrents->value());
    // Queueing system
    session->setQueueingSystemEnabled(isQueueingSystemEnabled());
    session->setMaxActiveDownloads(m_ui->spinMaxActiveDownloads->value());
    session->setMaxActiveUploads(m_ui->spinMaxActiveUploads->value());
    session->setMaxActiveTorrents(m_ui->spinMaxActiveTorrents->value());
    session->setIgnoreSlowTorrentsForQueueing(m_ui->checkIgnoreSlowTorrentsForQueueing->isChecked());
    session->setDownloadRateForSlowTorrents(m_ui->spinDownloadRateForSlowTorrents->value());
    session->setUploadRateForSlowTorrents(m_ui->spinUploadRateForSlowTorrents->value());
    session->setSlowTorrentsInactivityTimer(m_ui->spinSlowTorrentsInactivityTimer->value());

    const QList<BitTorrent::ShareLimitAction> actIndex =
    {
        BitTorrent::ShareLimitAction::Stop,
        BitTorrent::ShareLimitAction::Remove,
        BitTorrent::ShareLimitAction::RemoveWithContent,
        BitTorrent::ShareLimitAction::EnableSuperSeeding
    };
    session->setShareLimits({
        .ratioLimit = getMaxRatio(),
        .seedingTimeLimit = getMaxSeedingMinutes(),
        .inactiveSeedingTimeLimit = getMaxInactiveSeedingMinutes(),
        .mode = m_ui->comboShareLimitsMode->currentData().value<BitTorrent::ShareLimitsMode>(),
        .action = actIndex.value(m_ui->comboRatioLimitAct->currentIndex())
    });

    session->setAddTrackersEnabled(m_ui->checkEnableAddTrackers->isChecked());
    session->setAdditionalTrackers(m_ui->textTrackers->toPlainText());

    session->setAddTrackersFromURLEnabled(m_ui->checkAddTrackersFromURL->isChecked());
    session->setAdditionalTrackersURL(m_ui->textTrackersURL->text());
}

void OptionsDialog::loadRSSTabOptions()
{
    const auto *rssSession = RSS::Session::instance();
    const auto *autoDownloader = RSS::AutoDownloader::instance();

    m_ui->checkRSSEnable->setChecked(rssSession->isProcessingEnabled());
    m_ui->spinRSSRefreshInterval->setValue(rssSession->refreshInterval());
    m_ui->spinRSSFetchDelay->setValue(rssSession->fetchDelay().count());
    m_ui->spinRSSMaxArticlesPerFeed->setValue(rssSession->maxArticlesPerFeed());
    m_ui->checkRSSAutoDownloaderEnable->setChecked(autoDownloader->isProcessingEnabled());
    m_ui->textSmartEpisodeFilters->setPlainText(autoDownloader->smartEpisodeFilters().join(u'\n'));
    m_ui->checkSmartFilterDownloadRepacks->setChecked(autoDownloader->downloadRepacks());

    connect(m_ui->btnEditRules, &QPushButton::clicked, this, [this]
    {
        emit rssDownloaderRequested();
    });
}

void OptionsDialog::saveRSSTabOptions() const
{
    auto *rssSession = RSS::Session::instance();
    auto *autoDownloader = RSS::AutoDownloader::instance();

    rssSession->setProcessingEnabled(m_ui->checkRSSEnable->isChecked());
    rssSession->setRefreshInterval(m_ui->spinRSSRefreshInterval->value());
    rssSession->setFetchDelay(std::chrono::seconds(m_ui->spinRSSFetchDelay->value()));
    rssSession->setMaxArticlesPerFeed(m_ui->spinRSSMaxArticlesPerFeed->value());
    autoDownloader->setProcessingEnabled(m_ui->checkRSSAutoDownloaderEnable->isChecked());
    autoDownloader->setSmartEpisodeFilters(m_ui->textSmartEpisodeFilters->toPlainText().split(u'\n', Qt::SkipEmptyParts));
    autoDownloader->setDownloadRepacks(m_ui->checkSmartFilterDownloadRepacks->isChecked());
}

void OptionsDialog::loadSearchTabOptions()
{
    const auto *pref = Preferences::instance();

    m_ui->groupStoreSearchJobs->setChecked(pref->storeSearchJobs());
    m_ui->checkStoreSearchJobResults->setChecked(pref->storeSearchJobResults());
    m_ui->searchHistoryLengthSpinBox->setValue(pref->searchHistoryLength());
    m_ui->checkCloseSearchTabWithMiddleClick->setChecked(pref->closeSearchTabWithMiddleClick());

    addDependency(m_ui->groupStoreSearchJobs, {m_ui->rowStoreSearchJobResults});
    connect(m_ui->searchPluginsButton, &QPushButton::clicked, this, &ThisType::searchPluginsRequested);
}

void OptionsDialog::saveSearchTabOptions() const
{
    auto *pref = Preferences::instance();

    pref->setStoreSearchJobs(m_ui->groupStoreSearchJobs->isChecked());
    pref->setStoreSearchJobResults(m_ui->checkStoreSearchJobResults->isChecked());
    pref->setSearchHistoryLength(m_ui->searchHistoryLengthSpinBox->value());
    pref->setCloseSearchTabWithMiddleClick(m_ui->checkCloseSearchTabWithMiddleClick->isChecked());
}

#ifndef DISABLE_WEBUI
void OptionsDialog::loadWebUITabOptions()
{
    const auto *pref = Preferences::instance();

    m_ui->textWebUIHttpsCert->setMode(FileSystemPathEdit::Mode::FileOpen);
    m_ui->textWebUIHttpsCert->setFileNameFilter(tr("Certificate") + u" (*.cer *.crt *.pem)");
    m_ui->textWebUIHttpsCert->setDialogCaption(tr("Select certificate"));
    m_ui->textWebUIHttpsKey->setMode(FileSystemPathEdit::Mode::FileOpen);
    m_ui->textWebUIHttpsKey->setFileNameFilter(tr("Private key") + u" (*.key *.pem)");
    m_ui->textWebUIHttpsKey->setDialogCaption(tr("Select private key"));
    m_ui->textWebUIRootFolder->setMode(FileSystemPathEdit::Mode::DirectoryOpen);
    m_ui->textWebUIRootFolder->setDialogCaption(tr("Choose Alternative UI files location"));

    m_webUIErrorBanner = new Banner(Banner::Type::Error);
    static_cast<QVBoxLayout *>(m_ui->sectionWebUI->layout())->insertWidget(1, m_webUIErrorBanner);
    updateWebUIError();
    connect(app()->webUI(), &WebUI::error, this, &ThisType::updateWebUIError);

    m_ui->checkWebUI->setChecked(pref->isWebUIEnabled());
    m_ui->textWebUIAddress->setText(pref->getWebUIAddress());
    m_ui->spinWebUIPort->setValue(pref->getWebUIPort());
    m_ui->checkWebUIUPnP->setChecked(pref->useUPnPForWebUIPort());
    m_ui->checkWebUIHttps->setChecked(pref->isWebUIHttpsEnabled());
    webUIHttpsCertChanged(pref->getWebUIHttpsCertificatePath());
    webUIHttpsKeyChanged(pref->getWebUIHttpsKeyPath());
    m_ui->textWebUIUsername->setText(pref->getWebUIUsername());

    // API Key
    if (const QString apiKey = pref->getWebUIApiKey(); Utils::APIKey::isValid(apiKey))
        m_currentAPIKey = apiKey;
    else
        m_currentAPIKey.clear();
    setupWebUIAPIKey();

    m_ui->checkBypassLocalAuth->setChecked(!pref->isWebUILocalAuthEnabled());
    m_ui->checkBypassAuthSubnetWhitelist->setChecked(pref->isWebUIAuthSubnetWhitelistEnabled());
    m_ui->IPSubnetWhitelistButton->setEnabled(m_ui->checkBypassAuthSubnetWhitelist->isChecked());
    m_ui->spinBanCounter->setValue(pref->getWebUIMaxAuthFailCount());
    m_ui->spinBanDuration->setValue(pref->getWebUIBanDuration().count());
    m_ui->spinSessionTimeout->setValue(pref->getWebUISessionTimeout());
    m_ui->spinBoxWebUISessionsCountLimit->setValue(pref->getWebUISessionsCountLimit());
    // Alternative UI
    m_ui->groupAltWebUI->setChecked(pref->isAltWebUIEnabled());
    m_ui->textWebUIRootFolder->setSelectedPath(pref->getWebUIRootFolder());
    // Security
    m_ui->checkClickjacking->setChecked(pref->isWebUIClickjackingProtectionEnabled());
    m_ui->checkCSRFProtection->setChecked(pref->isWebUICSRFProtectionEnabled());
    m_ui->checkSecureCookie->setChecked(pref->isWebUISecureCookieEnabled());
    m_ui->groupHostHeaderValidation->setChecked(pref->isWebUIHostHeaderValidationEnabled());
    m_ui->textServerDomains->setText(pref->getServerDomains());
    // Custom HTTP headers
    m_ui->groupWebUIAddCustomHTTPHeaders->setChecked(pref->isWebUICustomHTTPHeadersEnabled());
    m_ui->textWebUICustomHTTPHeaders->setPlainText(pref->getWebUICustomHTTPHeaders());
    // Reverse proxy
    m_ui->groupEnableReverseProxySupport->setChecked(pref->isWebUIReverseProxySupportEnabled());
    m_ui->textTrustedReverseProxiesList->setText(pref->getWebUITrustedReverseProxiesList());
    // DynDNS
    m_ui->checkDynDNS->setChecked(pref->isDynDNSEnabled());
    m_ui->comboDNSService->setCurrentIndex(static_cast<int>(pref->getDynDNSService()));
    m_ui->domainNameTxt->setText(pref->getDynDomainName());
    m_ui->DNSUsernameTxt->setText(pref->getDynDNSUsername());

    connect(m_ui->textWebUIHttpsCert, &FileSystemPathLineEdit::selectedPathChanged, this, &OptionsDialog::webUIHttpsCertChanged);
    connect(m_ui->textWebUIHttpsKey, &FileSystemPathLineEdit::selectedPathChanged, this, &OptionsDialog::webUIHttpsKeyChanged);

    m_ui->btnWebUIAPIKeyCopy->setIcon(Design::icon(u"copy"_s, Design::Token::TextPrimary));
    m_ui->btnWebUIAPIKeyRotate->setIcon(Design::icon(u"refresh"_s, Design::Token::TextPrimary));
    m_ui->btnWebUIAPIKeyDelete->setIcon(Design::icon(u"trash"_s, Design::Token::TextPrimary));
    m_ui->webUIUsernameError->setField(m_ui->textWebUIUsername);
    m_ui->webUIPasswordError->setField(m_ui->textWebUIPassword);

    // The other settings are used only by a running WebUI
    QList<QWidget *> webUIRows = otherRows(m_ui->tabWebUIPage->widget(), m_ui->checkWebUI);
    addDependency(m_ui->checkWebUI, webUIRows);
    addDependency(m_ui->checkWebUIHttps, {m_ui->rowHttpsCert, m_ui->rowHttpsKey});
    addDependency(m_ui->groupAltWebUI, {rowOf(m_ui->textWebUIRootFolder)});
    addDependency(m_ui->groupHostHeaderValidation, {m_ui->rowServerDomains});
    addDependency(m_ui->groupWebUIAddCustomHTTPHeaders, {m_ui->rowCustomHTTPHeaders});
    addDependency(m_ui->groupEnableReverseProxySupport, {m_ui->rowTrustedProxies});
    addDependency(m_ui->checkDynDNS, otherRows(m_ui->checkDynDNS->parentWidget()->parentWidget(), m_ui->checkDynDNS));

    connect(m_ui->btnWebUIAPIKeyGenerate, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyRotateClicked);
    connect(m_ui->btnWebUIAPIKeyCopy, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyCopyClicked);
    connect(m_ui->btnWebUIAPIKeyRotate, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyRotateClicked);
    connect(m_ui->btnWebUIAPIKeyDelete, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyDeleteClicked);

    connect(m_ui->checkBypassAuthSubnetWhitelist, &QAbstractButton::toggled, m_ui->IPSubnetWhitelistButton, &QWidget::setEnabled);
}

void OptionsDialog::saveWebUITabOptions() const
{
    auto *pref = Preferences::instance();

    // Alternative UI
    pref->setAltWebUIEnabled(validValue(m_ui->groupAltWebUI).toBool());
    pref->setWebUIRootFolder(Path(validValue(m_ui->textWebUIRootFolder).toString()));
    // Security
    pref->setWebUIClickjackingProtectionEnabled(m_ui->checkClickjacking->isChecked());
    pref->setWebUICSRFProtectionEnabled(m_ui->checkCSRFProtection->isChecked());
    pref->setWebUISecureCookieEnabled(m_ui->checkSecureCookie->isChecked());
    pref->setWebUIHostHeaderValidationEnabled(m_ui->groupHostHeaderValidation->isChecked());
    pref->setServerDomains(m_ui->textServerDomains->text());
    // Custom HTTP headers
    pref->setWebUICustomHTTPHeadersEnabled(m_ui->groupWebUIAddCustomHTTPHeaders->isChecked());
    pref->setWebUICustomHTTPHeaders(m_ui->textWebUICustomHTTPHeaders->toPlainText());
    // Reverse proxy
    pref->setWebUIReverseProxySupportEnabled(m_ui->groupEnableReverseProxySupport->isChecked());
    pref->setWebUITrustedReverseProxiesList(m_ui->textTrustedReverseProxiesList->text());
    // DynDNS
    pref->setDynDNSEnabled(m_ui->checkDynDNS->isChecked());
    pref->setDynDNSService(static_cast<DNS::Service>(m_ui->comboDNSService->currentIndex()));
    pref->setDynDomainName(m_ui->domainNameTxt->text());
    pref->setDynDNSUsername(m_ui->DNSUsernameTxt->text());
    if (const QString password = m_ui->DNSPasswordTxt->text(); !password.isEmpty())
        pref->setDynDNSPassword(password);
}

void OptionsDialog::saveWebUIServerOptions() const
{
    auto *pref = Preferences::instance();

    pref->setWebUIEnabled(isWebUIEnabled());
    pref->setWebUIAddress(m_ui->textWebUIAddress->text());
    pref->setWebUIPort(m_ui->spinWebUIPort->value());
    pref->setUPnPForWebUIPort(m_ui->checkWebUIUPnP->isChecked());
    pref->setWebUIHttpsEnabled(m_ui->checkWebUIHttps->isChecked());
    pref->setWebUIHttpsCertificatePath(Path(validValue(m_ui->textWebUIHttpsCert).toString()));
    pref->setWebUIHttpsKeyPath(Path(validValue(m_ui->textWebUIHttpsKey).toString()));
}

void OptionsDialog::saveWebUIAuthenticationOptions() const
{
    auto *pref = Preferences::instance();

    pref->setWebUIMaxAuthFailCount(m_ui->spinBanCounter->value());
    pref->setWebUIBanDuration(std::chrono::seconds {m_ui->spinBanDuration->value()});
    pref->setWebUISessionTimeout(m_ui->spinSessionTimeout->value());
    pref->setWebUISessionsCountLimit(m_ui->spinBoxWebUISessionsCountLimit->value());
    if (const QString username = webUIUsername(); isValidWebUIUsernameLength(username) && isValidWebUIUsernameCharacterSet(username))
        pref->setWebUIUsername(username);
    if (const QString password = webUIPassword(); isValidWebUIPasswordLength(password))
        pref->setWebUIPassword(Utils::Password::PBKDF2::generate(password));
    pref->setWebUILocalAuthEnabled(!m_ui->checkBypassLocalAuth->isChecked());
    pref->setWebUIAuthSubnetWhitelistEnabled(m_ui->checkBypassAuthSubnetWhitelist->isChecked());
}

void OptionsDialog::updateWebUIError()
{
    m_webUIErrorBanner->setText(tr("WebUI configuration failed. Reason: %1").arg(app()->webUI()->errorMessage()));
    m_webUIErrorBanner->setVisible(app()->webUI()->isErrored());
}

void OptionsDialog::onBtnWebUIAPIKeyCopyClicked()
{
    if (!m_currentAPIKey.isEmpty())
    {
        QApplication::clipboard()->setText(m_currentAPIKey);
        Toast::show(window(), Toast::Type::Success, tr("The API key was copied."));
    }
}

void OptionsDialog::onBtnWebUIAPIKeyRotateClicked()
{
    // A first key can be made without a question because nothing stops working
    if (!m_currentAPIKey.isEmpty())
    {
        const QMessageBox::StandardButton button = QMessageBox::question(this, tr("Rotate API key")
            , tr("Rotate this API key? The current key will immediately stop working and a new key will be generated.")
            , (QMessageBox::Yes | QMessageBox::No), QMessageBox::No);
        if (button != QMessageBox::Yes)
            return;
    }

    m_currentAPIKey = Utils::APIKey::generate();
    setupWebUIAPIKey();

    auto *preferences = Preferences::instance();
    preferences->setWebUIApiKey(m_currentAPIKey);
    preferences->apply();
    Toast::show(window(), Toast::Type::Plain, tr("Saved"));
}

void OptionsDialog::onBtnWebUIAPIKeyDeleteClicked()
{
    const QString title = tr("Delete API key");
    const QString message = tr("Delete this API key? The current key will immediately stop working.");
    const QMessageBox::StandardButton button = QMessageBox::question(
        this, title, message, (QMessageBox::Yes | QMessageBox::No), QMessageBox::No);

    if (button == QMessageBox::Yes)
    {
        m_currentAPIKey.clear();
        setupWebUIAPIKey();

        auto *preferences = Preferences::instance();
        preferences->setWebUIApiKey(m_currentAPIKey);
        preferences->apply();
    }
}

void OptionsDialog::setupWebUIAPIKey()
{
    const bool hasKey = Utils::APIKey::isValid(m_currentAPIKey);
    m_ui->textWebUIAPIKey->setText(hasKey ? maskAPIKey(m_currentAPIKey) : QString());
    m_ui->btnWebUIAPIKeyRotate->setToolTip(tr("Rotate API key"));
    m_ui->btnWebUIAPIKeyRotate->setAccessibleName(tr("Rotate API key"));
    m_ui->btnWebUIAPIKeyGenerate->setVisible(!hasKey);
    for (QWidget *widget : std::initializer_list<QWidget *> {m_ui->textWebUIAPIKey, m_ui->btnWebUIAPIKeyCopy, m_ui->btnWebUIAPIKeyRotate, m_ui->btnWebUIAPIKeyDelete})
        widget->setVisible(hasKey);
}
#endif // DISABLE_WEBUI

void OptionsDialog::initializeLanguageCombo()
{
    // List language files
    const QStringList langFiles = QDir(u":/lang"_s).entryList({u"qbittorrent_*.qm"_s}, QDir::Files, QDir::Name);
    for (const QString &langFile : langFiles)
    {
        const QString langCode = QStringView(langFile).sliced(12).chopped(3).toString(); // remove "qbittorrent_" and ".qm"
        m_ui->comboLanguage->addItem(Utils::Misc::languageToLocalizedString(langCode), langCode);
    }
}

SettingsPage *OptionsDialog::settingsPage(const int page) const
{
    return static_cast<SettingsPage *>(m_ui->tabOption->widget(page));
}

PageView OptionsDialog::currentView() const
{
    PageView view;
    view.isSubpage = m_isNarrow;
    view.isNavigationVisible = false;
    view.headerHeight = m_isNarrow ? Design::Size::PAGE_HEADER : 0;
    view.actions = m_isNarrow ? m_pageCombo : nullptr;
    view.sidebarContent = m_navigation;
    return view;
}

void OptionsDialog::focusNavigation()
{
    if (m_isNarrow)
        m_pageCombo->setFocus();
    else
        m_pageList->setFocus();
}

void OptionsDialog::setNarrow(const bool value)
{
    m_isNarrow = value;
    for (int page = 0; page < PAGE_COUNT; ++page)
        settingsPage(page)->setNarrow(value);
}

void OptionsDialog::setCurrentPage(const int page)
{
    if ((page < 0) || (page >= PAGE_COUNT) || (m_pageCombo->findData(page) < 0))
        return;

    // A page that was asked for has priority over the search
    if (m_pageList->item(page)->isHidden())
        m_searchEdit->clear();

    m_ui->tabOption->setCurrentIndex(page);
    m_pageList->setCurrentRow(page);
    m_pageCombo->setCurrentIndex(m_pageCombo->findData(page));
    m_storeCurrentPage = page;
}

void OptionsDialog::filterSettings(const QString &text)
{
    const QString filter = text.trimmed();
    const int currentPage = m_storeCurrentPage.get(TAB_UI);
    int firstPage = -1;
    bool isCurrentPageMatching = false;
    for (int page = 0; page < PAGE_COUNT; ++page)
    {
        if (m_pageCombo->findData(page) < 0)
            continue;

        const bool isMatching = (settingsPage(page)->setFilter(filter) > 0);
        m_pageList->item(page)->setHidden(!isMatching);
        if (isMatching && (firstPage < 0))
            firstPage = page;
        if (isMatching && (page == currentPage))
            isCurrentPageMatching = true;
    }

    if (firstPage < 0)
    {
        m_noResultsState->setTitle(tr("No options match “%1”.").arg(filter));
        m_ui->tabOption->setCurrentWidget(m_noResultsState);
        return;
    }

    setCurrentPage(isCurrentPageMatching ? currentPage : firstPage);
}

void OptionsDialog::showInput(QWidget *widget)
{
    for (int page = 0; page < PAGE_COUNT; ++page)
    {
        SettingsPage *settingsPage = this->settingsPage(page);
        if (!settingsPage->isAncestorOf(widget))
            continue;

        m_searchEdit->clear();
        setCurrentPage(page);
        // The page gets its layout first
        QMetaObject::invokeMethod(widget, [settingsPage, widget]
        {
            settingsPage->ensureWidgetVisible(rowOf(widget), 0, 100);
            widget->setFocus(Qt::OtherFocusReason);
        }, Qt::QueuedConnection);
        return;
    }
}

void OptionsDialog::addDependency(QAbstractButton *button, const QList<QWidget *> &rows)
{
    m_dependencies.append({button, rows});
    connect(button, &QAbstractButton::toggled, this, &ThisType::updateDependencies);
}

void OptionsDialog::updateDependencies()
{
    // A row can depend on several switches, and a switch can be in a row that depends on another switch
    QHash<QWidget *, bool> states;
    for (const Dependency &dependency : asConst(m_dependencies))
    {
        QWidget *buttonRow = rowOf(dependency.button);
        const bool isOn = dependency.button->isChecked() && dependency.button->isEnabledTo(buttonRow) && states.value(buttonRow, true);
        for (QWidget *row : dependency.rows)
            states[row] = states.value(row, true) && isOn;
    }

    for (const auto &[row, isEnabled] : asConst(states).asKeyValueRange())
        row->setEnabled(isEnabled);
}

void OptionsDialog::watchInputs()
{
    const QHash<const QWidget *, int> applyGroups =
    {
        {m_ui->cardListeningPort, GROUP_LISTENING_PORT},
        {m_ui->cardProxy, GROUP_PROXY},
        {m_ui->cardWebUIServer, GROUP_WEBUI_SERVER},
        {m_ui->cardWebUIAuth, GROUP_WEBUI_AUTHENTICATION}
    };

    for (int page = 0; page < PAGE_COUNT; ++page)
    {
        for (QWidget *widget : asConst(settingsPage(page)->findChildren<QWidget *>()))
        {
            if (!isInput(widget) || isPartOfInput(widget))
                continue;

            const QWidget *row = rowOf(widget);
            Q_ASSERT(row);
            const int group = applyGroups.value(row->parentWidget(), page);
            m_inputs.append({.widget = widget, .group = group, .savedValue = inputValue(widget)});

            const auto handleChange = [this, widget, group](const int delay)
            {
                handleInputChanged(widget, group, delay);
            };
            if (const auto *checkBox = qobject_cast<QCheckBox *>(widget))
                connect(checkBox, &QCheckBox::toggled, this, [handleChange] { handleChange(0); });
            else if (const auto *comboBox = qobject_cast<QComboBox *>(widget))
                connect(comboBox, qComboBoxCurrentIndexChanged, this, [handleChange] { handleChange(0); });
            else if (const auto *spinBox = qobject_cast<QSpinBox *>(widget))
                connect(spinBox, &QSpinBox::valueChanged, this, [handleChange] { handleChange(SAVE_DELAY_NUMBER); });
            else if (const auto *doubleSpinBox = qobject_cast<QDoubleSpinBox *>(widget))
                connect(doubleSpinBox, &QDoubleSpinBox::valueChanged, this, [handleChange] { handleChange(SAVE_DELAY_NUMBER); });
            else if (const auto *timeEdit = qobject_cast<QTimeEdit *>(widget))
                connect(timeEdit, &QTimeEdit::timeChanged, this, [handleChange] { handleChange(SAVE_DELAY_NUMBER); });
            else if (const auto *lineEdit = qobject_cast<QLineEdit *>(widget))
                connect(lineEdit, &QLineEdit::textChanged, this, [handleChange] { handleChange(SAVE_DELAY_TEXT); });
            else if (const auto *textEdit = qobject_cast<QPlainTextEdit *>(widget))
                connect(textEdit, &QPlainTextEdit::textChanged, this, [handleChange] { handleChange(SAVE_DELAY_TEXT); });
            else if (const auto *pathEdit = qobject_cast<FileSystemPathEdit *>(widget))
                connect(pathEdit, &FileSystemPathEdit::selectedPathChanged, this, [handleChange] { handleChange(SAVE_DELAY_TEXT); });
        }
    }
}

void OptionsDialog::handleInputChanged(QWidget *widget, const int group, const int delay)
{
    if (m_applyBars.contains(group))
    {
        if (widget == m_ui->textWebUIUsername)
            m_ui->webUIUsernameError->setText({});
        else if (widget == m_ui->textWebUIPassword)
            m_ui->webUIPasswordError->setText({});
        updateApplyBars();
        return;
    }

    validateInputs();
    if (m_isRestoring)
        return;

    m_changedGroups.insert(group);
    m_saveTimer.start(delay);
}

void OptionsDialog::validateInputs()
{
    m_invalidInputs.clear();

    for (const Input &input : asConst(m_inputs))
    {
        if (const auto *pathEdit = qobject_cast<const FileSystemPathEdit *>(input.widget); pathEdit && !pathEdit->errorText().isEmpty())
            m_invalidInputs.insert(pathEdit);
    }

    const bool areTimesOk = !m_ui->groupBoxSchedule->isChecked() || (m_ui->timeEditScheduleFrom->time() != m_ui->timeEditScheduleTo->time());
    m_ui->scheduleError->setText(areTimesOk ? QString() : tr("The start time and the end time can't be the same."));
    if (!areTimesOk)
        m_invalidInputs.unite({m_ui->timeEditScheduleFrom, m_ui->timeEditScheduleTo});

#ifndef DISABLE_WEBUI
    const bool isPathMissing = m_ui->groupAltWebUI->isChecked() && m_ui->textWebUIRootFolder->selectedPath().isEmpty();
    m_ui->altWebUIPathError->setText(isPathMissing ? tr("The alternative WebUI files location cannot be blank.") : m_ui->textWebUIRootFolder->errorText());
    if (isPathMissing)
        m_invalidInputs.unite({m_ui->groupAltWebUI, m_ui->textWebUIRootFolder});
#endif
}

QVariant OptionsDialog::validValue(const QWidget *widget) const
{
    if (!m_invalidInputs.contains(widget))
        return inputValue(widget);

    const auto iter = std::ranges::find(m_inputs, widget, &Input::widget);
    return (iter != m_inputs.cend()) ? iter->savedValue : QVariant();
}

void OptionsDialog::updateApplyBars()
{
    QSet<int> pendingGroups;
    for (const Input &input : asConst(m_inputs))
    {
        if (m_applyBars.contains(input.group) && (inputValue(input.widget) != input.savedValue))
            pendingGroups.insert(input.group);
    }

    for (const auto &[group, applyBar] : asConst(m_applyBars).asKeyValueRange())
        applyBar->setPending(pendingGroups.contains(group));
    m_hasPendingChanges = !pendingGroups.isEmpty();
}

bool OptionsDialog::hasPendingChanges() const
{
    return m_hasPendingChanges;
}

bool OptionsDialog::applyPendingChanges()
{
    for (const int group : asConst(m_applyBars.keys()))
    {
        if (!applyGroup(group))
            return false;
    }
    return true;
}

bool OptionsDialog::applyGroup(const int group)
{
    QSet<int> groups {group};
#ifndef DISABLE_WEBUI
    if ((group == GROUP_WEBUI_SERVER) || (group == GROUP_WEBUI_AUTHENTICATION))
    {
        if (isWebUIEnabled())
        {
            // The WebUI does not start without a name and a password
            if (!webUIAuthenticationOk())
            {
                m_isWebUIServerWaiting = m_isWebUIServerWaiting || (group == GROUP_WEBUI_SERVER);
                return false;
            }
            groups.insert(GROUP_WEBUI_AUTHENTICATION);
        }
        if (m_isWebUIServerWaiting)
            groups.insert(GROUP_WEBUI_SERVER);
        m_isWebUIServerWaiting = false;
    }
#endif

    if (!saveGroups(groups).isEmpty())
        Toast::show(window(), Toast::Type::Plain, tr("Saved"));
    updateApplyBars();
    return true;
}

void OptionsDialog::restoreGroup(const int group)
{
    for (const Input &input : asConst(m_inputs))
    {
        if (input.group == group)
            setInputValue(input.widget, input.savedValue);
    }
#ifndef DISABLE_WEBUI
    if (group == GROUP_WEBUI_SERVER)
        m_isWebUIServerWaiting = false;
#endif
    updateApplyBars();
}

void OptionsDialog::saveChanges()
{
    m_saveTimer.stop();
    const QList<InputChange> changes = saveGroups(std::exchange(m_changedGroups, {}));
    if (changes.isEmpty())
        return;

    // A saved password cannot be shown again, so it cannot be restored
    const bool canUndo = std::ranges::none_of(changes, [](const InputChange &change) { return isPassword(change.widget); });
    const Toast *toast = Toast::show(window(), Toast::Type::Plain, tr("Saved"), (canUndo ? tr("Undo") : QString()));
    connect(toast, &Toast::actionTriggered, this, [this, changes]
    {
        QSet<int> groups;
        m_isRestoring = true;
        for (const InputChange &change : changes)
        {
            setInputValue(change.widget, change.oldValue);
            groups.insert(change.group);
        }
        m_isRestoring = false;
        saveGroups(groups);
    });
    m_toast = toast;
}

QList<OptionsDialog::InputChange> OptionsDialog::saveGroups(const QSet<int> &groups)
{
    validateInputs();

    QList<InputChange> changes;
    for (const Input &input : asConst(m_inputs))
    {
        if (groups.contains(input.group) && !m_invalidInputs.contains(input.widget) && (inputValue(input.widget) != input.savedValue))
            changes.append({.widget = input.widget, .group = input.group, .oldValue = input.savedValue});
    }
    if (changes.isEmpty())
        return {};

    for (const int group : groups)
        saveGroup(group);
    Preferences::instance()->apply();

    for (Input &input : m_inputs)
    {
        if (groups.contains(input.group) && !m_invalidInputs.contains(input.widget))
            input.savedValue = inputValue(input.widget);
    }
    return changes;
}

void OptionsDialog::saveGroup(const int group) const
{
    switch (group)
    {
    case TAB_UI:
        saveBehaviorTabOptions();
        break;
    case TAB_DOWNLOADS:
        saveDownloadsTabOptions();
        break;
    case TAB_NOTIFICATIONS:
        saveNotificationsTabOptions();
        m_advancedSettings->saveNotificationSettings();
        break;
    case TAB_CONNECTION:
        saveConnectionTabOptions();
        break;
    case TAB_SPEED:
        saveSpeedTabOptions();
        break;
    case TAB_BITTORRENT:
        saveBittorrentTabOptions();
        break;
    case TAB_SEARCH:
        saveSearchTabOptions();
        break;
    case TAB_RSS:
        saveRSSTabOptions();
        break;
#ifndef DISABLE_WEBUI
    case TAB_WEBUI:
        saveWebUITabOptions();
        break;
    case GROUP_WEBUI_SERVER:
        saveWebUIServerOptions();
        break;
    case GROUP_WEBUI_AUTHENTICATION:
        saveWebUIAuthenticationOptions();
        break;
#endif
    case TAB_ADVANCED:
        m_advancedSettings->saveAdvancedSettings();
        break;
    case GROUP_LISTENING_PORT:
        saveListeningPortOptions();
        break;
    case GROUP_PROXY:
        saveProxyOptions();
        break;
    default:
        break;
    }
}

void OptionsDialog::leave()
{
    hide();
    if (m_saveTimer.isActive())
        saveChanges();

    // The last change can still be undone while the message is shown
    if (m_toast)
        connect(m_toast, &QObject::destroyed, this, &QObject::deleteLater);
    else
        deleteLater();
}

void OptionsDialog::updateStopConditionInfo()
{
    QString text;
    switch (m_ui->stopConditionComboBox->currentData().value<BitTorrent::Torrent::StopCondition>())
    {
    case BitTorrent::Torrent::StopCondition::None:
        text = tr("No stop condition is set.");
        break;
    case BitTorrent::Torrent::StopCondition::MetadataReceived:
        text = tr("Torrent will stop after metadata is received.") + u' ' + tr("Torrents that have metadata initially will be added as stopped.");
        break;
    case BitTorrent::Torrent::StopCondition::FilesChecked:
        text = tr("Torrent will stop after files are initially checked.") + u' ' + tr("This will also download metadata if it wasn't there initially.");
        break;
    }
    m_ui->labelStopConditionInfo->setText(text);
}

bool OptionsDialog::isIPFilteringEnabled() const
{
    return m_ui->checkIPFilter->isChecked();
}

Net::ProxyType OptionsDialog::getProxyType() const
{
    return m_ui->comboProxyType->currentData().value<Net::ProxyType>();
}

int OptionsDialog::getPort() const
{
    return m_ui->spinPort->value();
}

void OptionsDialog::on_randomButton_clicked()
{
    // Range [1024: 65535]
    m_ui->spinPort->setValue(Utils::Random::rand(1024, 65535));
}

int OptionsDialog::getEncryptionSetting() const
{
    return m_ui->comboEncryption->currentIndex();
}

int OptionsDialog::getMaxActiveDownloads() const
{
    return m_ui->spinMaxActiveDownloads->value();
}

int OptionsDialog::getMaxActiveUploads() const
{
    return m_ui->spinMaxActiveUploads->value();
}

int OptionsDialog::getMaxActiveTorrents() const
{
    return m_ui->spinMaxActiveTorrents->value();
}

bool OptionsDialog::isQueueingSystemEnabled() const
{
    return m_ui->checkEnableQueueing->isChecked();
}

bool OptionsDialog::isDHTEnabled() const
{
    return m_ui->checkDHT->isChecked();
}

bool OptionsDialog::isLSDEnabled() const
{
    return m_ui->checkLSD->isChecked();
}

bool OptionsDialog::isUPnPEnabled() const
{
    return m_ui->checkUPnP->isChecked();
}

// Return Share ratio
qreal OptionsDialog::getMaxRatio() const
{
    if (m_ui->checkMaxRatio->isChecked())
        return m_ui->spinMaxRatio->value();
    return -1;
}

// Return Seeding Minutes
int OptionsDialog::getMaxSeedingMinutes() const
{
    if (m_ui->checkMaxSeedingMinutes->isChecked())
        return m_ui->spinMaxSeedingMinutes->value();
    return -1;
}

// Return Inactive Seeding Minutes
int OptionsDialog::getMaxInactiveSeedingMinutes() const
{
    return m_ui->checkMaxInactiveSeedingMinutes->isChecked()
        ? m_ui->spinMaxInactiveSeedingMinutes->value()
        : -1;
}

// Return max connections number
int OptionsDialog::getMaxConnections() const
{
    return limitValue(m_ui->spinMaxConnec);
}

int OptionsDialog::getMaxConnectionsPerTorrent() const
{
    return limitValue(m_ui->spinMaxConnecPerTorrent);
}

int OptionsDialog::getMaxUploads() const
{
    return limitValue(m_ui->spinMaxUploads);
}

int OptionsDialog::getMaxUploadsPerTorrent() const
{
    return limitValue(m_ui->spinMaxUploadsPerTorrent);
}

bool OptionsDialog::useAdditionDialog() const
{
    return m_ui->checkAdditionDialog->isChecked();
}

void OptionsDialog::toggleComboRatioLimitAct()
{
    // Verify if the share action button must be enabled
    m_ui->comboRatioLimitAct->setEnabled(m_ui->checkMaxRatio->isChecked() || m_ui->checkMaxSeedingMinutes->isChecked() || m_ui->checkMaxInactiveSeedingMinutes->isChecked());
}

void OptionsDialog::adjustProxyOptions()
{
    const auto currentProxyType = m_ui->comboProxyType->currentData().value<Net::ProxyType>();
    const bool isAuthSupported = ((currentProxyType == Net::ProxyType::SOCKS5)
            || (currentProxyType == Net::ProxyType::HTTP));

    m_ui->checkProxyAuth->setEnabled(isAuthSupported);

    if (currentProxyType == Net::ProxyType::None)
    {
        m_ui->labelProxyTypeUnavailable->setVisible(false);

        m_ui->textProxyIP->setEnabled(false);
        m_ui->spinProxyPort->setEnabled(false);

        m_ui->checkProxyHostnameLookup->setEnabled(false);
        m_ui->checkProxyRSS->setEnabled(false);
        m_ui->checkProxyMisc->setEnabled(false);
        m_ui->checkProxyBitTorrent->setEnabled(false);
        m_ui->checkProxyPeerConnections->setEnabled(false);
    }
    else
    {
        m_ui->textProxyIP->setEnabled(true);
        m_ui->spinProxyPort->setEnabled(true);

        m_ui->checkProxyBitTorrent->setEnabled(true);
        m_ui->checkProxyPeerConnections->setEnabled(true);

        if (currentProxyType == Net::ProxyType::SOCKS4)
        {
            m_ui->labelProxyTypeUnavailable->setVisible(true);

            m_ui->checkProxyHostnameLookup->setEnabled(false);
            m_ui->checkProxyRSS->setEnabled(false);
            m_ui->checkProxyMisc->setEnabled(false);
        }
        else
        {
            // SOCKS5 or HTTP
            m_ui->labelProxyTypeUnavailable->setVisible(false);

            m_ui->checkProxyHostnameLookup->setEnabled(true);
            m_ui->checkProxyRSS->setEnabled(true);
            m_ui->checkProxyMisc->setEnabled(true);
        }
    }

    updateDependencies();
}

void OptionsDialog::changeSMTPEncryptionPortInfoLabel()
{
    const Net::SMTPEncryptionType encryptionType = m_ui->comboSMTPEncryption->currentData().value<Net::SMTPEncryptionType>();
    int port = 0;
    switch (encryptionType)
    {
    case Net::SMTPEncryptionType::None:
        port = Net::SMTP_DEFAULT_PORT;
        break;
    case Net::SMTPEncryptionType::STARTTLS:
        port = Net::SMTP_DEFAULT_PORT_STARTTLS;
        break;
    case Net::SMTPEncryptionType::SMTPS:
        port = Net::SMTP_DEFAULT_PORT_SSL;
        break;
    }
    m_ui->labelSMTPEncryptionPortInfo->setText(tr("Default port: %1").arg(QString::number(port)));
}

bool OptionsDialog::isSplashScreenDisabled() const
{
    return !m_ui->checkShowSplash->isChecked();
}

void OptionsDialog::initializeStyleCombo()
{
#ifdef Q_OS_WIN
    m_ui->labelStyleHint->setText(tr("%1 is recommended for best compatibility with Windows dark mode"
            , "Fusion is recommended for best compatibility with Windows dark mode").arg(u"Fusion"_s));
#else
    m_ui->labelStyleHint->hide();
#endif

    m_ui->comboStyle->addItem(tr("System", "System default Qt style"), u"system"_s);
    m_ui->comboStyle->setItemData(0, tr("Let Qt decide the style for this system"), Qt::ToolTipRole);
    m_ui->comboStyle->insertSeparator(1);

    QStringList styleNames = QStyleFactory::keys();
    std::ranges::sort(styleNames, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());
    for (const QString &styleName : asConst(styleNames))
        m_ui->comboStyle->addItem(styleName, styleName);

    const QString prefStyleName = Preferences::instance()->getStyle();
    const QString selectedStyleName = prefStyleName.isEmpty() ? QApplication::style()->name() : prefStyleName;
    const int styleIndex = m_ui->comboStyle->findData(selectedStyleName, Qt::UserRole, Qt::MatchFixedString);
    m_ui->comboStyle->setCurrentIndex(std::max(0, styleIndex));
}

void OptionsDialog::initializeColorSchemeOptions()
{
    m_ui->comboColorScheme->addItem(tr("Dark", "Dark color scheme"), QVariant::fromValue(ColorScheme::Dark));
    m_ui->comboColorScheme->addItem(tr("Light", "Light color scheme"), QVariant::fromValue(ColorScheme::Light));
    m_ui->comboColorScheme->addItem(tr("System", "System color scheme"), QVariant::fromValue(ColorScheme::System));
    m_ui->comboColorScheme->setCurrentIndex(m_ui->comboColorScheme->findData(QVariant::fromValue(UIThemeManager::instance()->colorScheme())));
}

#ifdef Q_OS_WIN
bool OptionsDialog::WinStartup() const
{
    return m_ui->checkStartup->isChecked();
}
#endif

bool OptionsDialog::preAllocateAllFiles() const
{
    return m_ui->checkPreallocateAll->isChecked();
}

bool OptionsDialog::addTorrentsStopped() const
{
    return m_ui->checkAddStopped->isChecked();
}

// Proxy settings
bool OptionsDialog::isProxyEnabled() const
{
    return m_ui->comboProxyType->currentIndex();
}

QString OptionsDialog::getProxyIp() const
{
    return m_ui->textProxyIP->text().trimmed();
}

unsigned short OptionsDialog::getProxyPort() const
{
    return m_ui->spinProxyPort->value();
}

QString OptionsDialog::getProxyUsername() const
{
    return m_ui->textProxyUsername->text().trimmed();
}

QString OptionsDialog::getProxyPassword() const
{
    return m_ui->textProxyPassword->text().trimmed();
}

// Locale Settings
QString OptionsDialog::getLocale() const
{
    return m_ui->comboLanguage->itemData(m_ui->comboLanguage->currentIndex(), Qt::UserRole).toString();
}

void OptionsDialog::setLocale(const QString &localeStr)
{
    QString name;
    if (localeStr.startsWith(u"eo", Qt::CaseInsensitive))
    {
        name = u"eo"_s;
    }
    else if (localeStr.startsWith(u"ltg", Qt::CaseInsensitive))
    {
        name = u"ltg"_s;
    }
    else
    {
        QLocale locale(localeStr);
        if (locale.language() == QLocale::Uzbek)
            name = u"uz@Latn"_s;
        else if (locale.language() == QLocale::Azerbaijani)
            name = u"az@latin"_s;
        else if ((locale.language() == QLocale::Serbian) && localeStr.contains(u"latin", Qt::CaseInsensitive))
            name = u"sr@latin"_s;
        else
            name = locale.name();
    }
    // Attempt to find exact match
    int index = m_ui->comboLanguage->findData(name, Qt::UserRole);
    if (index < 0)
    {
        //Attempt to find a language match without a country
        const qsizetype pos = name.indexOf(u'_');
        if (pos > -1)
        {
            const QString lang = name.first(pos);
            index = m_ui->comboLanguage->findData(lang, Qt::UserRole);
        }
    }
    if (index < 0)
    {
        // Unrecognized, use US English
        index = m_ui->comboLanguage->findData(u"en"_s, Qt::UserRole);
        Q_ASSERT(index >= 0);
    }
    m_ui->comboLanguage->setCurrentIndex(index);
}

void OptionsDialog::on_addWatchedFolderButton_clicked()
{
    Preferences *const pref = Preferences::instance();
    const Path dir {QFileDialog::getExistingDirectory(
                this, tr("Select folder to monitor"), pref->getScanDirsLastPath().parentPath().toString())};
    if (dir.isEmpty())
        return;

    auto *dialog = new WatchedFolderOptionsDialog({}, this);
    dialog->setFolder(dir);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, dir, pref]()
    {
        try
        {
            m_watchedFoldersModel->addFolder(dir, dialog->watchedFolderOptions());
            m_watchedFoldersModel->apply();
            pref->setScanDirsLastPath(dir);
            Toast::show(window(), Toast::Type::Plain, tr("Saved"));
        }
        catch (const RuntimeError &err)
        {
            Toast::show(window(), Toast::Type::Error, err.message());
        }
    });

    dialog->open();
}

void OptionsDialog::updateWatchedFolderRows()
{
    qDeleteAll(m_watchedFolderRows);
    m_watchedFolderRows.clear();

    auto *cardLayout = static_cast<QVBoxLayout *>(m_ui->cardWatchedFolders->layout());
    for (int i = 0; i < m_watchedFoldersModel->rowCount(); ++i)
    {
        const QPersistentModelIndex index = m_watchedFoldersModel->index(i, 0);
        const QString path = index.data().toString();

        auto *buttons = new QWidget;
        auto *optionsButton = new QPushButton(tr("Options.."));
        optionsButton->setAccessibleDescription(path);
        auto *removeButton = new QPushButton;
        removeButton->setProperty("kind", u"ghost"_s);
        removeButton->setIcon(Design::icon(u"trash"_s, Design::Token::TextPrimary));
        removeButton->setToolTip(tr("Remove"));
        removeButton->setAccessibleName(tr("Remove"));
        removeButton->setAccessibleDescription(path);
        auto *buttonsLayout = new QHBoxLayout(buttons);
        buttonsLayout->setContentsMargins(0, 0, 0, 0);
        buttonsLayout->setSpacing(8);
        buttonsLayout->addWidget(optionsButton);
        buttonsLayout->addWidget(removeButton);
        connect(optionsButton, &QPushButton::clicked, this, [this, index] { editWatchedFolderOptions(index); });
        connect(removeButton, &QPushButton::clicked, this, [this, index] { removeWatchedFolder(index); });

        auto *row = new SettingRow(Utils::Gui::breakableName(path).toHtmlEscaped(), buttons);
        cardLayout->insertWidget(i, row);
        m_watchedFolderRows.append(row);
    }
}

void OptionsDialog::removeWatchedFolder(const QModelIndex &index)
{
    if (!index.isValid())
        return;

    const Path path {index.data().toString()};
    const TorrentFilesWatcher::WatchedFolderOptions options = m_watchedFoldersModel->folderOptions(index.row());
    m_watchedFoldersModel->removeRow(index.row());
    m_watchedFoldersModel->apply();

    const Toast *toast = Toast::show(window(), Toast::Type::Plain, tr("Removed “%1”.").arg(path.toString()), tr("Undo"));
    connect(toast, &Toast::actionTriggered, this, [this, path, options]
    {
        try
        {
            m_watchedFoldersModel->addFolder(path, options);
            m_watchedFoldersModel->apply();
        }
        catch (const RuntimeError &err)
        {
            Toast::show(window(), Toast::Type::Error, err.message());
        }
    });
    m_toast = toast;
}

void OptionsDialog::editWatchedFolderOptions(const QModelIndex &index)
{
    if (!index.isValid())
        return;

    auto *dialog = new WatchedFolderOptionsDialog(m_watchedFoldersModel->folderOptions(index.row()), this);
    dialog->setFolder(Path(index.data().toString()));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, index = QPersistentModelIndex(index)]
    {
        // The index could be invalidated while the dialog was displayed,
        // for example, if you deleted the folder using the Web API.
        if (index.isValid())
        {
            m_watchedFoldersModel->setFolderOptions(index.row(), dialog->watchedFolderOptions());
            m_watchedFoldersModel->apply();
            Toast::show(window(), Toast::Type::Plain, tr("Saved"));
        }
    });

    dialog->open();
}

// Return Filter object to apply to BT session
Path OptionsDialog::getFilter() const
{
    return m_ui->textFilterPath->selectedPath();
}

#ifndef DISABLE_WEBUI
void OptionsDialog::webUIHttpsCertChanged(const Path &path)
{
    const auto readResult = Utils::IO::readFile(path, Utils::Net::MAX_SSL_FILE_SIZE);
    const bool isCertValid = Utils::Net::isSSLCertificatesValid(readResult.value_or(QByteArray()));

    m_ui->textWebUIHttpsCert->setSelectedPath(path);
    m_ui->lblSslCertStatus->setPixmap(Design::icon((isCertValid ? u"lock"_s : u"warning"_s)
        , (isCertValid ? Design::Token::StatusCompleted : Design::Token::StatusWarning)).pixmap(Design::Size::ICON));
}

void OptionsDialog::webUIHttpsKeyChanged(const Path &path)
{
    const auto readResult = Utils::IO::readFile(path, Utils::Net::MAX_SSL_FILE_SIZE);
    const bool isKeyValid = !Utils::SSLKey::load(readResult.value_or(QByteArray())).isNull();

    m_ui->textWebUIHttpsKey->setSelectedPath(path);
    m_ui->lblSslKeyStatus->setPixmap(Design::icon((isKeyValid ? u"lock"_s : u"warning"_s)
        , (isKeyValid ? Design::Token::StatusCompleted : Design::Token::StatusWarning)).pixmap(Design::Size::ICON));
}

bool OptionsDialog::isWebUIEnabled() const
{
    return m_ui->checkWebUI->isChecked();
}

QString OptionsDialog::webUIUsername() const
{
    return m_ui->textWebUIUsername->text();
}

QString OptionsDialog::webUIPassword() const
{
    return m_ui->textWebUIPassword->text();
}

bool OptionsDialog::webUIAuthenticationOk()
{
    const QString username = webUIUsername();
    const bool dontChangePassword = webUIPassword().isEmpty() && !Preferences::instance()->getWebUIPassword().isEmpty();

    QString usernameError;
    if (!isValidWebUIUsernameLength(username))
        usernameError = tr("The WebUI username must be at least 3 characters long.");
    else if (!isValidWebUIUsernameCharacterSet(username))
        usernameError = tr("The WebUI username must not contain a colon.");
    m_ui->webUIUsernameError->setText(usernameError);

    const bool isPasswordOk = dontChangePassword || isValidWebUIPasswordLength(webUIPassword());
    m_ui->webUIPasswordError->setText(isPasswordOk ? QString() : tr("The WebUI password must be at least 6 characters long."));

    if (usernameError.isEmpty() && isPasswordOk)
        return true;

    showInput(usernameError.isEmpty() ? m_ui->textWebUIPassword : m_ui->textWebUIUsername);
    return false;
}
#endif

void OptionsDialog::showConnectionTab()
{
    setCurrentPage(TAB_CONNECTION);
}

void OptionsDialog::showSpeedWidgetSetting()
{
    setCurrentPage(TAB_ADVANCED);
    showInput(m_advancedSettings->speedWidgetSetting());
}

void OptionsDialog::showRSSTab()
{
    setCurrentPage(TAB_RSS);
}

#ifndef DISABLE_WEBUI
void OptionsDialog::on_registerDNSBtn_clicked()
{
    const auto service = static_cast<DNS::Service>(m_ui->comboDNSService->currentIndex());
    QDesktopServices::openUrl(Net::DNSUpdater::getRegistrationUrl(service));
}
#endif

void OptionsDialog::on_IpFilterRefreshBtn_clicked()
{
    if (m_refreshingIpFilter) return;
    m_refreshingIpFilter = true;
    // Updating program preferences
    BitTorrent::Session *const session = BitTorrent::Session::instance();
    session->setIPFilteringEnabled(true);
    session->setIPFilterFile({}); // forcing Session reload filter file
    session->setIPFilterFile(getFilter());
    connect(session, &BitTorrent::Session::IPFilterParsed, this, &OptionsDialog::handleIPFilterParsed);
    setCursor(QCursor(Qt::WaitCursor));
}

void OptionsDialog::handleIPFilterParsed(bool error, int ruleCount)
{
    setCursor(QCursor(Qt::ArrowCursor));
    if (error)
        Toast::show(window(), Toast::Type::Error, tr("Failed to parse the provided IP filter"));
    else
        Toast::show(window(), Toast::Type::Success, tr("Successfully parsed the provided IP filter: %1 rules were applied.", "%1 is a number").arg(ruleCount));
    m_refreshingIpFilter = false;
    disconnect(BitTorrent::Session::instance(), &BitTorrent::Session::IPFilterParsed, this, &OptionsDialog::handleIPFilterParsed);
}

void OptionsDialog::on_banListButton_clicked()
{
    auto *dialog = new BanListOptionsDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this]
    {
        Preferences::instance()->apply();
        Toast::show(window(), Toast::Type::Plain, tr("Saved"));
    });
    dialog->open();
}

void OptionsDialog::on_IPSubnetWhitelistButton_clicked()
{
    auto *dialog = new IPSubnetWhitelistOptionsDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this]
    {
        Preferences::instance()->apply();
        Toast::show(window(), Toast::Type::Plain, tr("Saved"));
    });
    dialog->open();
}
