/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015-2025  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2020, Will Da Silva <will@willdasilva.xyz>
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

#include "searchwidget.h"

#include <utility>

#include <QComboBox>
#include <QCompleter>
#include <QDebug>
#include <QEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QKeyEvent>
#include <QLabel>
#include <QList>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QObject>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStringList>
#include <QStringListModel>
#include <QThread>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/logger.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/search/searchhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/utils/bytearray.h"
#include "base/utils/compare.h"
#include "base/utils/datetime.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "base/utils/io.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/design/emptystate.h"
#include "gui/design/feedback.h"
#include "gui/design/pageactions.h"
#include "gui/design/pageview.h"
#include "gui/design/sidebaritemdelegate.h"
#include "gui/interfaces/iguiapplication.h"
#include "gui/lineedit.h"
#include "gui/transferlistfilterswidgetitem.h"
#include "searchjobwidget.h"
#include "searchpluginselectdialog.h"

const int HISTORY_FILE_MAX_SIZE = 10 * 1024 * 1024;
const int SESSION_FILE_MAX_SIZE = 10 * 1024 * 1024;
const int RESULTS_FILE_MAX_SIZE = 10 * 1024 * 1024;

const QString DATA_FOLDER_NAME = u"SearchUI"_s;
const QString HISTORY_FILE_NAME = u"History.txt"_s;
const QString SESSION_FILE_NAME = u"Session.json"_s;

const QString KEY_SESSION_TABS = u"Tabs"_s;
const QString KEY_SESSION_CURRENTTAB = u"CurrentTab"_s;
const QString KEY_TAB_ID = u"ID"_s;
const QString KEY_TAB_SEARCHPATTERN = u"SearchPattern"_s;
const QString KEY_RESULT_FILENAME = u"FileName"_s;
const QString KEY_RESULT_FILEURL = u"FileURL"_s;
const QString KEY_RESULT_FILESIZE = u"FileSize"_s;
const QString KEY_RESULT_SEEDERSCOUNT = u"SeedersCount"_s;
const QString KEY_RESULT_LEECHERSCOUNT = u"LeechersCount"_s;
const QString KEY_RESULT_ENGINENAME = u"EngineName"_s;
const QString KEY_RESULT_ENGINEFULLNAME = u"EngineFullName"_s;
const QString KEY_RESULT_SITEURL = u"SiteURL"_s;
const QString KEY_RESULT_DESCRLINK = u"DescrLink"_s;
const QString KEY_RESULT_PUBDATE = u"PubDate"_s;

namespace
{
    class SearchHistorySortModel final : public QSortFilterProxyModel
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(SearchHistorySortModel)

    public:
        using QSortFilterProxyModel::QSortFilterProxyModel;

    private:
        bool lessThan(const QModelIndex &left, const QModelIndex &right) const override
        {
            const int result = m_naturalCompare(left.data(sortRole()).toString(), right.data(sortRole()).toString());
            return result < 0;
        }

        Utils::Compare::NaturalCompare<Qt::CaseInsensitive> m_naturalCompare;
    };

    struct TabData
    {
        QString tabID;
        QString searchPattern;
    };

    struct SessionData
    {
        QList<TabData> tabs;
        QString currentTabID;
    };

    QIcon statusIcon(const SearchJobWidget::Status status)
    {
        switch (status)
        {
        case SearchJobWidget::Status::Ongoing:
            return Design::icon(u"refresh"_s);
        case SearchJobWidget::Status::Error:
            return Design::icon(u"error-circle"_s, Design::Token::StatusError);
        default:
            return Design::icon(u"search"_s);
        }
    }

    Path makeDataFilePath(const QString &fileName)
    {
        return specialFolderLocation(SpecialFolder::Data) / Path(DATA_FOLDER_NAME) / Path(fileName);
    }

    nonstd::expected<QStringList, QString> loadHistory(const Path &filePath)
    {
        const auto readResult = Utils::IO::readFile(filePath, HISTORY_FILE_MAX_SIZE);
        if (!readResult)
        {
            if (readResult.error().status == Utils::IO::ReadError::NotExist)
                return {};

            return nonstd::unexpected(readResult.error().message);
        }

        const QList<QByteArrayView> lines = Utils::ByteArray::splitToViews(readResult.value(), "\n");
        QStringList history;
        history.reserve(lines.size());
        for (const QByteArrayView line : lines)
            history.append(QString::fromUtf8(line));

        return history;
    }

    nonstd::expected<SessionData, QString> loadSession(const Path &filePath)
    {
        const auto readResult = Utils::IO::readFile(filePath, SESSION_FILE_MAX_SIZE);
        if (!readResult)
        {
            if (readResult.error().status == Utils::IO::ReadError::NotExist)
                return {};

            return nonstd::unexpected(readResult.error().message);
        }

        const QString formatErrorMsg = SearchWidget::tr("Invalid data format.");
        QJsonParseError jsonError;
        const QJsonDocument sessionDoc = QJsonDocument::fromJson(readResult.value(), &jsonError);
        if (jsonError.error != QJsonParseError::NoError)
            return nonstd::unexpected(jsonError.errorString());

        if (!sessionDoc.isObject())
            return nonstd::unexpected(formatErrorMsg);

        const QJsonObject sessionObj = sessionDoc.object();
        const QJsonValue tabsVal = sessionObj[KEY_SESSION_TABS];
        if (!tabsVal.isArray())
            return nonstd::unexpected(formatErrorMsg);

        QList<TabData> tabs;
        QSet<QString> tabIDs;
        for (const QJsonValue &tabVal : asConst(tabsVal.toArray()))
        {
            if (!tabVal.isObject())
                return nonstd::unexpected(formatErrorMsg);

            const QJsonObject tabObj = tabVal.toObject();

            const QJsonValue tabIDVal = tabObj[KEY_TAB_ID];
            if (!tabIDVal.isString())
                return nonstd::unexpected(formatErrorMsg);

            const QJsonValue patternVal = tabObj[KEY_TAB_SEARCHPATTERN];
            if (!patternVal.isString())
                return nonstd::unexpected(formatErrorMsg);

            const QString tabID = tabIDVal.toString();
            tabIDs.insert(tabID);
            tabs.emplaceBack(TabData {tabID, patternVal.toString()});
            if (tabs.size() != tabIDs.size()) // duplicate ID
                return nonstd::unexpected(formatErrorMsg);
        }

        const QJsonValue currentTabVal = sessionObj[KEY_SESSION_CURRENTTAB];
        if (!currentTabVal.isString())
            return nonstd::unexpected(formatErrorMsg);

        return SessionData {.tabs = tabs, .currentTabID = currentTabVal.toString()};
    }

    nonstd::expected<QList<SearchResult>, QString> loadSearchResults(const Path &filePath)
    {
        const auto readResult = Utils::IO::readFile(filePath, RESULTS_FILE_MAX_SIZE);
        if (!readResult)
        {
            if (readResult.error().status != Utils::IO::ReadError::NotExist)
            {
                return nonstd::unexpected(readResult.error().message);
            }

            return {};
        }

        const QString formatErrorMsg = SearchWidget::tr("Invalid data format.");
        QJsonParseError jsonError;
        const QJsonDocument searchResultsDoc = QJsonDocument::fromJson(readResult.value(), &jsonError);
        if (jsonError.error != QJsonParseError::NoError)
            return nonstd::unexpected(jsonError.errorString());

        if (!searchResultsDoc.isArray())
            return nonstd::unexpected(formatErrorMsg);

        const QJsonArray resultsList = searchResultsDoc.array();
        QList<SearchResult> searchResults;
        for (const QJsonValue &resultVal : resultsList)
        {
            if (!resultVal.isObject())
                return nonstd::unexpected(formatErrorMsg);

            const QJsonObject resultObj = resultVal.toObject();
            SearchResult &searchResult = searchResults.emplaceBack();

            if (const QJsonValue fileNameVal = resultObj[KEY_RESULT_FILENAME]; fileNameVal.isString())
                searchResult.fileName = fileNameVal.toString();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue fileURLVal = resultObj[KEY_RESULT_FILEURL]; fileURLVal.isString())
                searchResult.fileUrl= fileURLVal.toString();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue fileSizeVal = resultObj[KEY_RESULT_FILESIZE]; fileSizeVal.isDouble())
                searchResult.fileSize= fileSizeVal.toInteger();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue seedersCountVal = resultObj[KEY_RESULT_SEEDERSCOUNT]; seedersCountVal.isDouble())
                searchResult.nbSeeders = seedersCountVal.toInteger();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue leechersCountVal = resultObj[KEY_RESULT_LEECHERSCOUNT]; leechersCountVal.isDouble())
                searchResult.nbLeechers = leechersCountVal.toInteger();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue engineNameVal = resultObj[KEY_RESULT_ENGINENAME]; engineNameVal.isString())
                searchResult.engineName = engineNameVal.toString();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue engineFullNameVal = resultObj[KEY_RESULT_ENGINEFULLNAME]; engineFullNameVal.isString())
            {
                searchResult.engineFullName = engineFullNameVal.toString();
            }
            else if (engineFullNameVal.isUndefined())
            {
                // this key may not exist when upgrading from a previous qbt version, so reuse the short engine name instead
                searchResult.engineFullName = searchResult.engineName;
            }
            else
            {
                return nonstd::unexpected(formatErrorMsg);
            }

            if (const QJsonValue siteURLVal = resultObj[KEY_RESULT_SITEURL]; siteURLVal.isString())
                searchResult.siteUrl = siteURLVal.toString();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue descrLinkVal = resultObj[KEY_RESULT_DESCRLINK]; descrLinkVal.isString())
                searchResult.descrLink = descrLinkVal.toString();
            else
                return nonstd::unexpected(formatErrorMsg);

            if (const QJsonValue pubDateVal = resultObj[KEY_RESULT_PUBDATE]; pubDateVal.isDouble())
                searchResult.pubDate = QDateTime::fromSecsSinceEpoch(pubDateVal.toInteger());
            else
                return nonstd::unexpected(formatErrorMsg);
        }

        return searchResults;
    }
}

class SearchWidget::DataStorage final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DataStorage)

public:
    using QObject::QObject;

    void loadSession(bool withSearchResults);
    void storeSession(const SessionData &sessionData);
    void removeSession();
    void storeTab(const QString &tabID, const QList<SearchResult> &searchResults);
    void removeTab(const QString &tabID);
    void loadHistory();
    void storeHistory(const QStringList &history);
    void removeHistory();

signals:
    void historyLoaded(const QStringList &history);
    void sessionLoaded(const SessionData &sessionData);
    void tabLoaded(const QString &tabID, const QString &searchPattern, const QList<SearchResult> &searchResults);
};

SearchWidget::SearchWidget(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_ioThread {new QThread}
    , m_dataStorage {new DataStorage}
{
    m_stack = new QStackedWidget(this);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_stack);

    m_noPluginsState = new EmptyState(u"plugin"_s, this);
    m_noPluginsState->setTitle(tr("There aren't any search plugins installed."));
    connect(m_noPluginsState->addButton({}, tr("Search plugins..."), true), &QPushButton::clicked, this, &SearchWidget::pluginsButtonClicked);
    m_stack->addWidget(m_noPluginsState);

    createHeaderActions();
    createSidebarContent();
    createStartPage();

    const auto *searchManager = SearchPluginManager::instance();
    const auto onPluginChanged = [this]()
    {
        fillPluginComboBox();
        fillCatCombobox();
        selectActivePage();
    };
    connect(searchManager, &SearchPluginManager::pluginInstalled, this, onPluginChanged);
    connect(searchManager, &SearchPluginManager::pluginUninstalled, this, onPluginChanged);
    connect(searchManager, &SearchPluginManager::pluginUpdated, this, onPluginChanged);
    connect(searchManager, &SearchPluginManager::pluginEnabled, this, onPluginChanged);

    // Fill in category combobox
    onPluginChanged();

    connect(m_pluginBox, &QComboBox::currentIndexChanged, this, &SearchWidget::selectMultipleBox);
    connect(m_pluginBox, &QComboBox::currentIndexChanged, this, &SearchWidget::fillCatCombobox);

    // The search field is in the page header, so the shortcuts belong to the window
    const auto addShortcut = [this](const QKeySequence &keys, const auto &function)
    {
        auto *shortcut = new QShortcut(keys, this, nullptr, nullptr, Qt::WindowShortcut);
        connect(shortcut, &QShortcut::activated, this, function);
    };
    addShortcut(QKeySequence::Find, [this] { toggleFocusBetweenLineEdits(); });
    addShortcut((Qt::CTRL | Qt::Key_E), [this] { toggleFocusBetweenLineEdits(); });
    addShortcut(QKeySequence::Close, [this]
    {
        if (m_currentSearchTab)
            closeTab(m_currentSearchTab);
    });

    m_historyLength = Preferences::instance()->searchHistoryLength();
    m_storeOpenedTabs = Preferences::instance()->storeSearchJobs();
    m_storeOpenedTabsResults = Preferences::instance()->storeSearchJobResults();
    connect(Preferences::instance(), &Preferences::changed, this, &SearchWidget::onPreferencesChanged);

    m_dataStorage->moveToThread(m_ioThread.get());
    connect(m_ioThread.get(), &QThread::finished, m_dataStorage, &QObject::deleteLater);
    m_ioThread->setObjectName("SearchWidget m_ioThread");
    m_ioThread->start();

    loadHistory();
    restoreSession();
}

SearchWidget::~SearchWidget()
{
    qDebug("Search destruction");
    // The main window can have taken them already
    delete m_headerActions;
    delete m_sidebarContent;
}

void SearchWidget::createHeaderActions()
{
    m_headerActions = new PageActions;

    m_patternEdit = new LineEdit(m_headerActions);
    m_patternEdit->setProperty("search", true);
    m_patternEdit->setFixedHeight(Design::Size::CONTROL);
    m_patternEdit->setMinimumWidth(100);
    m_patternEdit->setAccessibleName(tr("Search pattern"));
    m_patternEdit->setPlaceholderText(tr("Search..."));
    const QString searchPatternHint = u"<html><head/><body><p>"
        + tr("A phrase to search for.") + u"<br>"
        + tr("Spaces in a search term may be protected by double quotes.")
        + u"</p><p>"
        + tr("Example:", "Search phrase example")
        + u"<br>"
        + tr("<b>foo bar</b>: search for <b>foo</b> and <b>bar</b>",
                 "Search phrase example, illustrates quotes usage, a pair of "
                 "space delimited words, individual words are highlighted")
        + u"<br>"
        + tr("<b>&quot;foo bar&quot;</b>: search for <b>foo bar</b>",
                 "Search phrase example, illustrates quotes usage, double quoted"
                 "pair of space delimited words, the whole pair is highlighted")
        + u"</p></body></html>";
    m_patternEdit->setToolTip(searchPatternHint);

    m_categoryBox = new QComboBox(m_headerActions);
    m_categoryBox->setAccessibleName(tr("Category"));
    m_pluginBox = new QComboBox(m_headerActions);
    m_pluginBox->setAccessibleName(tr("Plugins"));
    for (QComboBox *box : {m_categoryBox, m_pluginBox})
    {
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMinimumContentsLength(4);
        box->setMinimumWidth(100);
        box->setMaximumWidth(160);
        box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    m_searchButton = new QPushButton(tr("Search"), m_headerActions);
    m_searchButton->setProperty("kind", u"primary"_s);
    m_searchButton->setEnabled(false);
    m_stopButton = new QPushButton(tr("Stop"), m_headerActions);

    m_headerActions->addWidget(m_patternEdit, 3);
    m_headerActions->addWidget(m_categoryBox, 2);
    m_headerActions->addWidget(m_pluginBox, 2);
    m_headerActions->addWidget(m_searchButton);
    m_headerActions->addWidget(m_stopButton);
    m_stopButton->hide();
    m_headerActions->hide();

    connect(m_searchButton, &QPushButton::clicked, this, &SearchWidget::searchButtonClicked);
    connect(m_stopButton, &QPushButton::clicked, this, &SearchWidget::stopButtonClicked);
    connect(m_patternEdit, &LineEdit::returnPressed, m_searchButton, &QPushButton::click);
    connect(m_patternEdit, &LineEdit::textEdited, this, &SearchWidget::searchTextEdited);
    connect(m_patternEdit, &LineEdit::textChanged, this, [this](const QString &text)
    {
        m_searchButton->setEnabled(!text.trimmed().isEmpty());
    });
}

void SearchWidget::createSidebarContent()
{
    m_sidebarContent = new QWidget;
    m_tabList = new QListWidget(m_sidebarContent);
    m_tabList->setFrameShape(QFrame::NoFrame);
    m_tabList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tabList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tabList->setDragDropMode(QAbstractItemView::InternalMove);
    m_tabList->setMouseTracking(true);
    m_tabList->setAccessibleName(tr("Searches"));
    m_tabList->setItemDelegate(new SidebarItemDelegate(m_tabList));
    m_tabList->viewport()->setAutoFillBackground(false);
    m_tabList->viewport()->installEventFilter(this);
    m_tabList->installEventFilter(this);

    auto *group = new TransferListFiltersWidgetItem(tr("Searches"), m_tabList, m_sidebarContent);
    auto *layout = new QVBoxLayout(m_sidebarContent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(group, 1);
    layout->addStretch(0);
    connect(group, &TransferListFiltersWidgetItem::toggled, layout, [layout](const bool checked)
    {
        layout->setStretch(0, (checked ? 1 : 0));
        layout->setStretch(1, (checked ? 0 : 1));
    });
    group->setChecked(true);
    m_sidebarContent->hide();

    connect(m_tabList, &QListWidget::currentItemChanged, this, &SearchWidget::currentTabChanged);
    connect(m_tabList->model(), &QAbstractItemModel::rowsMoved, this, &SearchWidget::saveSession);
    connect(m_tabList, &QListWidget::itemDoubleClicked, this, [this](const QListWidgetItem *item)
    {
        // Reset current search pattern
        const QString pattern = tabOf(item)->searchPattern();
        if (pattern != m_patternEdit->text())
        {
            m_patternEdit->setText(pattern);
            m_isNewQueryString = false;
            adjustSearchButton();
        }
    });
}

void SearchWidget::createStartPage()
{
    m_startPage = new QWidget(this);
    m_recentSearchesLabel = new QLabel(tr("Recent searches"), m_startPage);
    m_recentSearchesLabel->setFont(Design::font(Design::TextStyle::BodyMedium));
    m_recentSearchesList = new QListWidget(m_startPage);
    m_recentSearchesList->setFrameShape(QFrame::NoFrame);
    m_recentSearchesList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recentSearchesList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_recentSearchesList->setSelectionMode(QAbstractItemView::NoSelection);
    m_recentSearchesList->setMouseTracking(true);
    m_recentSearchesList->setItemDelegate(new SidebarItemDelegate(m_recentSearchesList));
    m_recentSearchesLabel->setBuddy(m_recentSearchesList);

    auto *layout = new QVBoxLayout(m_startPage);
    layout->setContentsMargins(8, 16, 8, 8);
    layout->setSpacing(8);
    m_recentSearchesLabel->setContentsMargins(8, 0, 8, 0);
    layout->addWidget(m_recentSearchesLabel);
    layout->addWidget(m_recentSearchesList, 1);
    m_stack->addWidget(m_startPage);

    const auto search = [this](const QListWidgetItem *item)
    {
        m_patternEdit->setText(item->text());
        searchButtonClicked();
    };
    connect(m_recentSearchesList, &QListWidget::itemClicked, this, search);
    m_recentSearchesList->installEventFilter(this);
    updateRecentSearches();
}

void SearchWidget::updateRecentSearches()
{
    m_recentSearchesList->clear();
    const QStringList history = m_searchPatternCompleterModel ? m_searchPatternCompleterModel->stringList() : QStringList();
    // The newest search is the last one of the history
    for (auto iter = history.crbegin(); iter != history.crend(); ++iter)
    {
        if (iter->isEmpty())
            continue;

        auto *item = new QListWidgetItem(Design::icon(u"clock"_s), *iter, m_recentSearchesList);
        item->setToolTip(*iter);
        item->setData(SidebarItemDelegate::CountRole, 0);
    }
    const bool hasSearches = (m_recentSearchesList->count() > 0);
    m_recentSearchesLabel->setVisible(hasSearches);
    m_recentSearchesList->setVisible(hasSearches);
}

PageView SearchWidget::currentView() const
{
    if (m_stack->currentWidget() == m_noPluginsState)
        return {.title = tr("Search")};

    PageView view;
    view.headerHeight = 52;
    view.isNavigationHighlighted = !m_currentSearchTab;
    view.actions = m_headerActions;
    view.sidebarContent = m_tabWidgets.isEmpty() ? nullptr : m_sidebarContent.get();
    return view;
}

void SearchWidget::showStartPage()
{
    m_isNewQueryString = true;
    m_tabList->setCurrentItem(nullptr);
    m_tabList->clearSelection();
    giveFocusToSearchInput();
}

bool SearchWidget::eventFilter(QObject *object, QEvent *event)
{
    // The lists also send events while they are deleted, and then they cannot be used
    switch (event->type())
    {
    case QEvent::KeyPress:
    case QEvent::ContextMenu:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
        break;
    default:
        return QWidget::eventFilter(object, event);
    }

    if ((object == m_tabList) && (event->type() == QEvent::KeyPress))
    {
        const auto *keyEvent = static_cast<QKeyEvent *>(event);
        if ((keyEvent->key() == Qt::Key_Delete) && m_currentSearchTab)
        {
            closeTab(m_currentSearchTab);
            return true;
        }
    }
    else if ((object == m_tabList) && (event->type() == QEvent::ContextMenu))
    {
        // Only from the keyboard: the mouse events go to the viewport
        if (m_currentSearchTab)
            showTabMenu(m_currentSearchTab);
        return true;
    }
    else if ((object == m_recentSearchesList) && (event->type() == QEvent::KeyPress))
    {
        const auto *keyEvent = static_cast<QKeyEvent *>(event);
        QListWidgetItem *item = m_recentSearchesList->currentItem();
        if (item && ((keyEvent->key() == Qt::Key_Return) || (keyEvent->key() == Qt::Key_Enter)))
        {
            emit m_recentSearchesList->itemClicked(item);
            return true;
        }
    }
    else if (m_tabList && (object == m_tabList->viewport()))
    {
        const bool isPress = (event->type() == QEvent::MouseButtonPress);
        if (!isPress && (event->type() != QEvent::MouseButtonRelease))
            return false;

        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton)
            return false;

        SearchJobWidget *tab = tabOf(m_tabList->itemAt(mouseEvent->position().toPoint()));
        if (tab && !isPress)
        {
            // Close tabs when middle-clicked
            if ((mouseEvent->button() == Qt::MiddleButton) && Preferences::instance()->closeSearchTabWithMiddleClick())
                closeTab(tab);
            else if (mouseEvent->button() == Qt::RightButton)
                showTabMenu(tab);
        }
        return true;
    }

    return QWidget::eventFilter(object, event);
}

void SearchWidget::onPreferencesChanged()
{
    const auto *pref = Preferences::instance();

    const bool storeOpenedTabs = pref->storeSearchJobs();
    const bool isStoreOpenedTabsChanged = storeOpenedTabs != m_storeOpenedTabs;
    if (isStoreOpenedTabsChanged)
    {
        m_storeOpenedTabs = storeOpenedTabs;
        if (m_storeOpenedTabs)
        {
            saveSession();
        }
        else
        {
            QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::removeSession);
        }
    }


    const bool storeOpenedTabsResults = pref->storeSearchJobResults();
    const bool isStoreOpenedTabsResultsChanged = storeOpenedTabsResults != m_storeOpenedTabsResults;
    if (isStoreOpenedTabsResultsChanged)
        m_storeOpenedTabsResults = storeOpenedTabsResults;

    if (isStoreOpenedTabsResultsChanged || isStoreOpenedTabsChanged)
    {
        if (m_storeOpenedTabsResults)
        {
            for (const SearchJobWidget *tab : asConst(tabs()))
            {
                QMetaObject::invokeMethod(m_dataStorage, [this, tabID = tab->id(), searchResults = tab->searchResults()]
                {
                    m_dataStorage->storeTab(tabID, searchResults);
                });
            }
        }
        else
        {
            for (const SearchJobWidget *tab : asConst(tabs()))
            {
                QMetaObject::invokeMethod(m_dataStorage, [this, tabID = tab->id()] { m_dataStorage->removeTab(tabID); });
            }
        }
    }

    const int historyLength = pref->searchHistoryLength();
    if (historyLength != m_historyLength)
    {
        if (m_historyLength <= 0)
        {
            createSearchPatternCompleter();
        }
        else
        {
            if (historyLength <= 0)
            {
                m_searchPatternCompleterModel->removeRows(0, m_searchPatternCompleterModel->rowCount());
                QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::removeHistory);
            }
            else if (historyLength < m_historyLength)
            {
                if (const int rowCount = m_searchPatternCompleterModel->rowCount(); rowCount > historyLength)
                {
                    m_searchPatternCompleterModel->removeRows(0, (rowCount - historyLength));
                    QMetaObject::invokeMethod(m_dataStorage, [this]
                    {
                        m_dataStorage->storeHistory(m_searchPatternCompleterModel->stringList());
                    });
                }
            }
        }

        m_historyLength = historyLength;
        updateRecentSearches();
    }
}

void SearchWidget::fillCatCombobox()
{
    m_categoryBox->clear();
    m_categoryBox->addItem(SearchPluginManager::categoryFullName(u"all"_s), u"all"_s);

    using QStrPair = std::pair<QString, QString>;
    QList<QStrPair> tmpList;
    const auto selectedPlugin = m_pluginBox->itemData(m_pluginBox->currentIndex()).toString();
    for (const QString &cat : asConst(SearchPluginManager::instance()->getPluginCategories(selectedPlugin)))
        tmpList << std::make_pair(SearchPluginManager::categoryFullName(cat), cat);
    std::ranges::sort(tmpList, [](const QStrPair &l, const QStrPair &r) { return (QString::localeAwareCompare(l.first, r.first) < 0); });

    for (const QStrPair &p : asConst(tmpList))
    {
        qDebug("Supported category: %s", qUtf8Printable(p.second));
        m_categoryBox->addItem(p.first, p.second);
    }

    if (m_categoryBox->count() > 1)
        m_categoryBox->insertSeparator(1);
}

void SearchWidget::fillPluginComboBox()
{
    m_pluginBox->clear();
    m_pluginBox->addItem(tr("Only enabled"), u"enabled"_s);
    m_pluginBox->addItem(tr("All plugins"), u"all"_s);
    m_pluginBox->addItem(tr("Select..."), u"multi"_s);

    using QStrPair = std::pair<QString, QString>;
    QList<QStrPair> tmpList;
    for (const QString &name : asConst(SearchPluginManager::instance()->enabledPlugins()))
        tmpList << std::make_pair(SearchPluginManager::instance()->pluginFullName(name), name);
    std::ranges::sort(tmpList, [](const QStrPair &l, const QStrPair &r) { return (QString::localeAwareCompare(l.first, r.first) < 0); });

    for (const QStrPair &p : asConst(tmpList))
        m_pluginBox->addItem(p.first, p.second);

    if (m_pluginBox->count() > 3)
        m_pluginBox->insertSeparator(3);
}

QString SearchWidget::selectedCategory() const
{
    return m_categoryBox->itemData(m_categoryBox->currentIndex()).toString();
}

QStringList SearchWidget::selectedPlugins() const
{
    const auto itemText = m_pluginBox->itemData(m_pluginBox->currentIndex()).toString();

    if (itemText == u"all")
        return SearchPluginManager::instance()->allPlugins();

    if ((itemText == u"enabled") || (itemText == u"multi"))
        return SearchPluginManager::instance()->enabledPlugins();

    return {itemText};
}

QString SearchWidget::generateTabID() const
{
    for (;;)
    {
        const QString tabID = QString::number(qHash(QDateTime::currentDateTimeUtc()));
        if (!m_tabWidgets.contains(tabID))
            return tabID;
    }

    return {};
}

void SearchWidget::addTab(const QString &tabID, SearchJobWidget *searchJobWdget)
{
    Q_ASSERT(!m_tabWidgets.contains(tabID));

    connect(searchJobWdget, &SearchJobWidget::statusChanged, this, [this, searchJobWdget]() { tabStatusChanged(searchJobWdget); });
    connect(searchJobWdget, &SearchJobWidget::resultsCountUpdated, this, [this, searchJobWdget] { updateTabItem(searchJobWdget); });
    connect(searchJobWdget, &SearchJobWidget::searchAgainRequested, this, [this, searchJobWdget] { refreshTab(searchJobWdget); });
    connect(searchJobWdget, &SearchJobWidget::pluginsRequested, this, &SearchWidget::pluginsButtonClicked);
    m_tabWidgets.insert(tabID, searchJobWdget);
    m_stack->addWidget(searchJobWdget);

    auto *item = new QListWidgetItem(m_tabList);
    item->setData(Qt::UserRole, tabID);
    item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
    updateTabItem(searchJobWdget);
    if (m_tabWidgets.size() == 1)
        emit viewChanged();
}

void SearchWidget::selectTab(const SearchJobWidget *tab)
{
    m_tabList->setCurrentItem(itemOf(tab));
}

SearchJobWidget *SearchWidget::tabOf(const QListWidgetItem *item) const
{
    return item ? m_tabWidgets.value(item->data(Qt::UserRole).toString()) : nullptr;
}

QListWidgetItem *SearchWidget::itemOf(const SearchJobWidget *tab) const
{
    for (int row = 0; tab && (row < m_tabList->count()); ++row)
    {
        if (QListWidgetItem *item = m_tabList->item(row); item->data(Qt::UserRole).toString() == tab->id())
            return item;
    }
    return nullptr;
}

QList<SearchJobWidget *> SearchWidget::tabs() const
{
    QList<SearchJobWidget *> result;
    for (int row = 0; row < m_tabList->count(); ++row)
    {
        if (SearchJobWidget *tab = tabOf(m_tabList->item(row)))
            result.append(tab);
    }
    return result;
}

void SearchWidget::updateTabItem(const SearchJobWidget *tab)
{
    QListWidgetItem *item = itemOf(tab);
    if (!item)
        return;

    const QString pattern = tab->searchPattern();
    // The results of a restored search can be unknown
    const QString count = (tab->status() != SearchJobWidget::Status::Ready) || (tab->totalResultsCount() > 0)
            ? QString::number(tab->totalResultsCount()) : QString();
    const QSignalBlocker blocker {m_tabList};
    item->setText(pattern);
    item->setIcon(statusIcon(tab->status()));
    item->setData(SidebarItemDelegate::CountRole, count);
    item->setData(Qt::AccessibleTextRole, (count.isEmpty() ? pattern : u"%1 (%2)"_s.arg(pattern, count)));
    item->setToolTip(tab->statusTip().isEmpty() ? pattern : u"%1\n%2"_s.arg(pattern, tab->statusTip()));
    m_tabList->viewport()->update();
}

void SearchWidget::updateHistory(const QString &newSearchPattern)
{
    if (m_historyLength <= 0)
        return;

    // The newest search is the last one
    const QStringList history = m_searchPatternCompleterModel->stringList();
    if (!history.isEmpty() && (history.last() == newSearchPattern))
        return;
    if (const qsizetype index = history.indexOf(newSearchPattern); index >= 0)
        m_searchPatternCompleterModel->removeRow(index);

    const int rowNum = m_searchPatternCompleterModel->rowCount();
    m_searchPatternCompleterModel->insertRow(rowNum);
    m_searchPatternCompleterModel->setData(m_searchPatternCompleterModel->index(rowNum, 0), newSearchPattern);
    if (m_searchPatternCompleterModel->rowCount() > m_historyLength)
        m_searchPatternCompleterModel->removeRow(0);
    updateRecentSearches();

    QMetaObject::invokeMethod(m_dataStorage, [this, history = m_searchPatternCompleterModel->stringList()]
    {
        m_dataStorage->storeHistory(history);
    });
}

void SearchWidget::loadHistory()
{
    if (m_historyLength <= 0)
        return;

    createSearchPatternCompleter();

    connect(m_dataStorage, &DataStorage::historyLoaded, this, [this](const QStringList &storedHistory)
    {
        if (m_historyLength <= 0)
            return;

        QStringList history = storedHistory;
        for (const QString &newPattern : asConst(m_searchPatternCompleterModel->stringList()))
        {
            if (!history.contains(newPattern))
                history.append(newPattern);
        }

        if (history.size() > m_historyLength)
            history.remove(0, (history.size() - m_historyLength));

        m_searchPatternCompleterModel->setStringList(history);
        updateRecentSearches();
    });

    QMetaObject::invokeMethod(m_dataStorage, &SearchWidget::DataStorage::loadHistory);
}

void SearchWidget::saveSession()
{
    if (!m_storeOpenedTabs)
        return;

    if (!m_isSessionRestored)
    {
        m_isSessionChanged = true;
        return;
    }

    SessionData sessionData;
    for (const SearchJobWidget *tab : asConst(tabs()))
        sessionData.tabs.emplaceBack(TabData {tab->id(), tab->searchPattern()});
    if (m_currentSearchTab)
        sessionData.currentTabID = m_currentSearchTab->id();

    QMetaObject::invokeMethod(m_dataStorage, [this, sessionData] { m_dataStorage->storeSession(sessionData); });
}

void SearchWidget::createSearchPatternCompleter()
{
    Q_ASSERT(!m_patternEdit->completer());

    m_searchPatternCompleterModel = new QStringListModel(this);
    auto *sortModel = new SearchHistorySortModel(this);
    sortModel->setSourceModel(m_searchPatternCompleterModel);
    sortModel->sort(0);
    auto *completer = new QCompleter(sortModel, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
    m_patternEdit->setCompleter(completer);
}

void SearchWidget::restoreSession()
{
    if (!m_storeOpenedTabs)
    {
        m_isSessionRestored = true;
        return;
    }

    connect(m_dataStorage, &DataStorage::tabLoaded, this
            , [this](const QString &tabID, const QString &searchPattern, const QList<SearchResult> &searchResults)
    {
        auto *restoredTab = new SearchJobWidget(tabID, searchPattern, searchResults, app(), this);
        addTab(tabID, restoredTab);
    });

    connect(m_dataStorage, &DataStorage::sessionLoaded, this, [this](const SessionData &sessionData)
    {
        // A search that was started in the meantime stays selected
        if (!m_currentSearchTab)
            selectTab(m_tabWidgets.value(sessionData.currentTabID));

        m_isSessionRestored = true;
        if (m_isSessionChanged)
            saveSession();
    });

    QMetaObject::invokeMethod(m_dataStorage, [this] { m_dataStorage->loadSession(m_storeOpenedTabsResults); });
}

void SearchWidget::selectActivePage()
{
    if (SearchPluginManager::instance()->allPlugins().isEmpty() && m_tabWidgets.isEmpty())
        m_stack->setCurrentWidget(m_noPluginsState);
    else if (m_currentSearchTab)
        m_stack->setCurrentWidget(m_currentSearchTab);
    else
        m_stack->setCurrentWidget(m_startPage);

    emit viewChanged();
}

void SearchWidget::currentTabChanged()
{
    m_currentSearchTab = tabOf(m_tabList->currentItem());

    if (!m_currentSearchTab)
        m_isNewQueryString = true;

    if (!m_isNewQueryString || (m_currentSearchTab && !m_patternEdit->hasFocus()))
    {
        m_isNewQueryString = false;
        m_patternEdit->setText(m_currentSearchTab->searchPattern());
    }

    adjustSearchButton();
    selectActivePage();
    saveSession();
}

void SearchWidget::selectMultipleBox([[maybe_unused]] const int index)
{
    const auto itemText = m_pluginBox->itemData(m_pluginBox->currentIndex()).toString();
    if (itemText == u"multi")
        pluginsButtonClicked();
}

void SearchWidget::toggleFocusBetweenLineEdits()
{
    if (m_patternEdit->hasFocus() && m_currentSearchTab)
    {
        m_currentSearchTab->lineEditSearchResultsFilter()->setFocus();
        m_currentSearchTab->lineEditSearchResultsFilter()->selectAll();
    }
    else
    {
        m_patternEdit->setFocus();
        m_patternEdit->selectAll();
    }
}

void SearchWidget::adjustSearchButton()
{
    const bool canStop = !m_isNewQueryString
            && (m_currentSearchTab && (m_currentSearchTab->status() == SearchJobWidget::Status::Ongoing));
    const bool hadFocus = m_searchButton->hasFocus() || m_stopButton->hasFocus();
    m_searchButton->setVisible(!canStop);
    m_stopButton->setVisible(canStop);
    if (hadFocus)
        (canStop ? m_stopButton : m_searchButton)->setFocus();
}

void SearchWidget::showTabMenu(SearchJobWidget *tab)
{
    QMenu *menu = new QMenu(this);

    if (tab->status() != SearchJobWidget::Status::Ongoing)
        menu->addAction(Design::icon(u"refresh"_s), tr("Refresh tab"), tab, [this, tab] { refreshTab(tab); });
    else
        menu->addAction(Design::icon(u"stop"_s), tr("Stop search"), tab, [tab] { tab->cancelSearch(); });

    menu->addSeparator();
    menu->addAction(Design::icon(u"close"_s), tr("Close tab"), tab, [this, tab] { closeTab(tab); });
    menu->addAction(tr("Close all tabs"), this, &SearchWidget::closeAllTabs);

    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(QCursor::pos());
}

void SearchWidget::pluginsButtonClicked()
{
    auto *dlg = new SearchPluginSelectDialog(SearchPluginManager::instance(), this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->open();
}

void SearchWidget::searchTextEdited(const QString &text)
{
    if (m_currentSearchTab)
    {
        m_isNewQueryString = m_currentSearchTab->searchPattern() != text;
        adjustSearchButton();
    }
}

void SearchWidget::giveFocusToSearchInput()
{
    if (m_stack->currentWidget() != m_noPluginsState)
        m_patternEdit->setFocus();
}

// Function called when we click on search button
void SearchWidget::searchButtonClicked()
{
    m_isNewQueryString = false;

    const QString pattern = m_patternEdit->text().trimmed();
    if (pattern.isEmpty())
        return;

    if (!Utils::ForeignApps::pythonInfo().isValid())
    {
        Toast::show(window(), Toast::Type::Error, tr("Please install Python to use the Search Engine."));
        return;
    }

    qDebug("Search with category: %s", qUtf8Printable(selectedCategory()));

    // Launch search
    auto *searchHandler = SearchPluginManager::instance()->startSearch(pattern, selectedCategory(), selectedPlugins());

    // Tab Addition
    const QString newTabID = generateTabID();
    auto *newTab = new SearchJobWidget(newTabID, searchHandler, app(), this);
    addTab(newTabID, newTab);
    selectTab(newTab);
    adjustSearchButton();
    updateHistory(pattern);
    saveSession();
}

void SearchWidget::stopButtonClicked()
{
    if (m_currentSearchTab)
        m_currentSearchTab->cancelSearch();
}

void SearchWidget::tabStatusChanged(SearchJobWidget *tab)
{
    updateTabItem(tab);

    if (tab == m_currentSearchTab)
        adjustSearchButton();

    if (tab->status() != SearchJobWidget::Status::Ongoing)
    {
        emit searchFinished(tab->status() == SearchJobWidget::Status::Error);

        if (m_storeOpenedTabsResults)
        {
            QMetaObject::invokeMethod(m_dataStorage, [this, tabID = tab->id(), searchResults = tab->searchResults()]
            {
                m_dataStorage->storeTab(tabID, searchResults);
            });
        }
    }
}

void SearchWidget::closeTab(SearchJobWidget *tab)
{
    const QString tabID = tab->id();
    // The next search of the list becomes the current one
    delete itemOf(tab);
    m_tabWidgets.remove(tabID);
    delete tab;

    QMetaObject::invokeMethod(m_dataStorage, [this, tabID] { m_dataStorage->removeTab(tabID); });
    selectActivePage();
    saveSession();
}

void SearchWidget::closeAllTabs()
{
    for (SearchJobWidget *tab : asConst(tabs()))
        closeTab(tab);
}

void SearchWidget::refreshTab(SearchJobWidget *searchJobWidget)
{
    if (!Utils::ForeignApps::pythonInfo().isValid())
    {
        Toast::show(window(), Toast::Type::Error, tr("Please install Python to use the Search Engine."));
        return;
    }

    // Re-launch search
    auto *searchHandler = SearchPluginManager::instance()->startSearch(searchJobWidget->searchPattern(), selectedCategory(), selectedPlugins());
    searchJobWidget->assignSearchHandler(searchHandler);
}

void SearchWidget::DataStorage::loadSession(const bool withSearchResults)
{
    const Path sessionFilePath = makeDataFilePath(SESSION_FILE_NAME);
    const auto loadResult = ::loadSession(sessionFilePath);
    if (!loadResult)
    {
        LogMsg(tr("Failed to load Search UI saved state data. File: \"%1\". Error: \"%2\"")
                .arg(sessionFilePath.toString(), loadResult.error()), Log::WARNING);
        emit sessionLoaded({});
        return;
    }

    const SessionData &sessionData = loadResult.value();

    for (const auto &[tabID, searchPattern] : sessionData.tabs)
    {
        QList<SearchResult> searchResults;

        if (withSearchResults)
        {
            const Path tabStateFilePath = makeDataFilePath(tabID + u".json");
            if (const auto loadTabStateResult = loadSearchResults(tabStateFilePath))
            {
                searchResults = loadTabStateResult.value();
            }
            else
            {
                LogMsg(tr("Failed to load saved search results. Tab: \"%1\". File: \"%2\". Error: \"%3\"")
                        .arg(searchPattern, tabStateFilePath.toString(), loadTabStateResult.error()), Log::WARNING);
            }
        }

        emit tabLoaded(tabID, searchPattern, searchResults);
    }

    emit sessionLoaded(sessionData);
}

void SearchWidget::DataStorage::storeSession(const SessionData &sessionData)
{
    QJsonArray tabsList;
    for (const auto &[tabID, searchPattern] : sessionData.tabs)
    {
        const QJsonObject tabObj {
            {u"ID"_s, tabID},
            {u"SearchPattern"_s, searchPattern}
        };
        tabsList.append(tabObj);
    }

    const QJsonObject sessionObj {
        {u"Tabs"_s, tabsList},
        {u"CurrentTab"_s, sessionData.currentTabID}
    };

    const Path sessionFilePath = makeDataFilePath(SESSION_FILE_NAME);
    const auto saveResult = Utils::IO::saveToFile(sessionFilePath, QJsonDocument(sessionObj).toJson(QJsonDocument::Compact));
    if (!saveResult)
    {
        LogMsg(tr("Failed to save Search UI state. File: \"%1\". Error: \"%2\"")
                .arg(sessionFilePath.toString(), saveResult.error()), Log::WARNING);
    }
}

void SearchWidget::DataStorage::removeSession()
{
    std::ignore = Utils::Fs::removeFile(makeDataFilePath(SESSION_FILE_NAME));
}

void SearchWidget::DataStorage::storeTab(const QString &tabID, const QList<SearchResult> &searchResults)
{
    QJsonArray searchResultsArray;
    for (const SearchResult &searchResult : searchResults)
    {
        searchResultsArray.append(QJsonObject {
            {KEY_RESULT_FILENAME, searchResult.fileName},
            {KEY_RESULT_FILEURL, searchResult.fileUrl},
            {KEY_RESULT_FILESIZE, searchResult.fileSize},
            {KEY_RESULT_SEEDERSCOUNT, searchResult.nbSeeders},
            {KEY_RESULT_LEECHERSCOUNT, searchResult.nbLeechers},
            {KEY_RESULT_ENGINENAME, searchResult.engineName},
            {KEY_RESULT_ENGINEFULLNAME, searchResult.engineFullName},
            {KEY_RESULT_SITEURL, searchResult.siteUrl},
            {KEY_RESULT_DESCRLINK, searchResult.descrLink},
            {KEY_RESULT_PUBDATE, Utils::DateTime::toSecsSinceEpoch(searchResult.pubDate)}
        });
    }

    const Path filePath = makeDataFilePath(tabID + u".json");
    const auto saveResult = Utils::IO::saveToFile(filePath, QJsonDocument(searchResultsArray).toJson(QJsonDocument::Compact));
    if (!saveResult)
    {
        LogMsg(tr("Failed to save search results. Tab: \"%1\". File: \"%2\". Error: \"%3\"")
                .arg(tabID, filePath.toString(), saveResult.error()), Log::WARNING);
    }
}

void SearchWidget::DataStorage::removeTab(const QString &tabID)
{
    std::ignore = Utils::Fs::removeFile(makeDataFilePath(tabID + u".json"));
}

void SearchWidget::DataStorage::loadHistory()
{
    const Path historyFilePath = makeDataFilePath(HISTORY_FILE_NAME);
    const auto loadResult = ::loadHistory(historyFilePath);
    if (!loadResult)
    {
        LogMsg(tr("Failed to load Search UI history. File: \"%1\". Error: \"%2\"")
                .arg(historyFilePath.toString(), loadResult.error()), Log::WARNING);
        return;
    }

    emit historyLoaded(loadResult.value());
}

void SearchWidget::DataStorage::storeHistory(const QStringList &history)
{
    const Path filePath = makeDataFilePath(HISTORY_FILE_NAME);
    const auto saveResult = Utils::IO::saveToFile(filePath, history.join(u'\n').toUtf8());
    if (!saveResult)
    {
        LogMsg(tr("Failed to save search history. File: \"%1\". Error: \"%2\"")
                .arg(filePath.toString(), saveResult.error()), Log::WARNING);
    }
}

void SearchWidget::DataStorage::removeHistory()
{
    std::ignore = Utils::Fs::removeFile(makeDataFilePath(HISTORY_FILE_NAME));
}

#include "searchwidget.moc"
