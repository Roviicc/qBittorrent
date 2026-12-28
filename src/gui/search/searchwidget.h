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

#pragma once

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QWidget>

#include "base/utils/thread.h"
#include "gui/guiapplicationcomponent.h"

class QComboBox;
class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QObject;
class QPushButton;
class QStackedWidget;
class QStringListModel;

class EmptyState;
class LineEdit;
class PageActions;
class SearchJobWidget;
struct PageView;

class SearchWidget : public GUIApplicationComponent<QWidget>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SearchWidget)

public:
    explicit SearchWidget(IGUIApplication *app, QWidget *parent);
    ~SearchWidget() override;

    PageView currentView() const;
    void giveFocusToSearchInput();
    // The page with the recent searches
    void showStartPage();

signals:
    void searchFinished(bool failed);
    void viewChanged();

private:
    bool eventFilter(QObject *object, QEvent *event) override;

    void createHeaderActions();
    void createSidebarContent();
    void createStartPage();
    void updateRecentSearches();

    void onPreferencesChanged();

    void pluginsButtonClicked();
    void searchButtonClicked();
    void stopButtonClicked();
    void searchTextEdited(const QString &text);
    void currentTabChanged();

    void tabStatusChanged(SearchJobWidget *tab);
    void updateTabItem(const SearchJobWidget *tab);

    void closeTab(SearchJobWidget *tab);
    void closeAllTabs();
    void refreshTab(SearchJobWidget *searchJobWidget);
    void showTabMenu(SearchJobWidget *tab);

    void selectMultipleBox(int index);
    void toggleFocusBetweenLineEdits();
    void adjustSearchButton();

    void fillCatCombobox();
    void fillPluginComboBox();
    void selectActivePage();

    QString selectedCategory() const;
    QStringList selectedPlugins() const;

    QString generateTabID() const;
    void addTab(const QString &tabID, SearchJobWidget *searchJobWdget);
    void selectTab(const SearchJobWidget *tab);
    SearchJobWidget *tabOf(const QListWidgetItem *item) const;
    QListWidgetItem *itemOf(const SearchJobWidget *tab) const;
    // In the order of the sidebar
    QList<SearchJobWidget *> tabs() const;

    void loadHistory();
    void restoreSession();
    void updateHistory(const QString &newSearchPattern);
    void saveSession();

    void createSearchPatternCompleter();

    QStackedWidget *m_stack = nullptr;
    EmptyState *m_noPluginsState = nullptr;
    QWidget *m_startPage = nullptr;
    QLabel *m_recentSearchesLabel = nullptr;
    QListWidget *m_recentSearchesList = nullptr;

    // They are shown in the page header and in the sidebar of the main window
    QPointer<PageActions> m_headerActions;
    QPointer<QWidget> m_sidebarContent;
    QPointer<QListWidget> m_tabList;
    LineEdit *m_patternEdit = nullptr;
    QComboBox *m_categoryBox = nullptr;
    QComboBox *m_pluginBox = nullptr;
    QPushButton *m_searchButton = nullptr;
    QPushButton *m_stopButton = nullptr;

    QPointer<SearchJobWidget> m_currentSearchTab; // Selected tab
    bool m_isNewQueryString = false;
    QHash<QString, SearchJobWidget *> m_tabWidgets;

    bool m_storeOpenedTabs = false;
    bool m_storeOpenedTabsResults = false;
    bool m_isSessionRestored = false;
    bool m_isSessionChanged = false;
    int m_historyLength = 0;

    Utils::Thread::UniquePtr m_ioThread;

    class DataStorage;
    DataStorage *m_dataStorage = nullptr;

    QStringListModel *m_searchPatternCompleterModel = nullptr;
};
