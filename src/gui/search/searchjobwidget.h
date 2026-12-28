/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2018-2025  Vladimir Golovnev <glassez@yandex.ru>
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
#include <QPersistentModelIndex>
#include <QSet>
#include <QStringList>
#include <QWidget>

#include "base/settingvalue.h"
#include "gui/guiaddtorrentmanager.h"
#include "gui/guiapplicationcomponent.h"

class QComboBox;
class QDoubleSpinBox;
class QHeaderView;
class QModelIndex;
class QPushButton;
class QSpinBox;
class QStandardItemModel;

class Banner;
class EmptyState;
class LineEdit;
class SearchResultDelegate;
class SearchHandler;
class SearchSortModel;
struct SearchResult;

template <typename T> class SettingValue;

namespace Ui
{
    class SearchJobWidget;
}

class SearchJobWidget final : public GUIApplicationComponent<QWidget>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SearchJobWidget)

public:
    enum class NameFilteringMode
    {
        Everywhere,
        OnlyNames
    };
    Q_ENUM(NameFilteringMode)

    enum class Status
    {
        Ready,
        Ongoing,
        Finished,
        Error,
        Aborted,
        NoResults
    };

    SearchJobWidget(const QString &id, const QString &searchPattern, const QList<SearchResult> &searchResults, IGUIApplication *app, QWidget *parent = nullptr);
    SearchJobWidget(const QString &id, SearchHandler *searchHandler, IGUIApplication *app, QWidget *parent = nullptr);
    ~SearchJobWidget() override;

    QString id() const;
    QString searchPattern() const;
    QList<SearchResult> searchResults() const;
    Status status() const;
    int visibleResultsCount() const;
    int totalResultsCount() const;
    LineEdit *lineEditSearchResultsFilter() const;

    void assignSearchHandler(SearchHandler *searchHandler);
    void cancelSearch();

signals:
    void resultsCountUpdated();
    void statusChanged();
    void searchAgainRequested();
    void pluginsRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void displayColumnHeaderMenu();

private:
    SearchJobWidget(const QString &id, IGUIApplication *app, QWidget *parent);

    bool eventFilter(QObject *object, QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

    void createFilterButtons();
    void createStates();
    void updatePage();
    void updateToolbar();
    void loadSettings();
    void saveSettings();
    void fitColumns();
    bool isColumnShown(int column) const;
    void setColumnShown(int column, bool shown);
    void setNameFilteringMode(NameFilteringMode mode);
    void updateSeedsFilter();
    void updateSizeFilter();
    void resetFilters();
    void filterSearchResults(const QString &name);
    void showFilterContextMenu();
    void searchFinished(bool cancelled);
    void searchFailed(const QString &errorMessage);
    void appendSearchResults(const QList<SearchResult> &results);
    void updateResultsCount();
    void setStatus(Status value);
    void downloadTorrent(const QModelIndex &rowIndex, AddTorrentOption option = AddTorrentOption::Default);
    void addTorrentToSession(const QString &source, const QPersistentModelIndex &nameIndex, AddTorrentOption option);
    void handleAddTorrentFailed(const QString &source, const QString &reason);
    void setRowData(const QPersistentModelIndex &nameIndex, int role, const QVariant &value);
    QHeaderView *header() const;
    int visibleColumnsCount() const;

    void downloadTorrents(AddTorrentOption option = AddTorrentOption::Default);
    void openTorrentPages();
    void copyTorrentURLs() const;
    void copyTorrentDownloadLinks() const;
    void copyTorrentNames() const;
    void copyField(int column) const;

    SettingValue<NameFilteringMode> m_nameFilteringMode;

    QString m_id;
    QString m_searchPattern;
    QString m_errorMessage;
    QStringList m_usedPlugins;
    QList<SearchResult> m_searchResults;
    Ui::SearchJobWidget *m_ui = nullptr;
    SearchHandler *m_searchHandler = nullptr;
    QStandardItemModel *m_searchListModel = nullptr;
    SearchSortModel *m_proxyModel = nullptr;
    SearchResultDelegate *m_delegate = nullptr;
    LineEdit *m_lineEditSearchResultsFilter = nullptr;

    QSpinBox *m_minSeeds = nullptr;
    QSpinBox *m_maxSeeds = nullptr;
    QDoubleSpinBox *m_minSize = nullptr;
    QDoubleSpinBox *m_maxSize = nullptr;
    QComboBox *m_minSizeUnit = nullptr;
    QComboBox *m_maxSizeUnit = nullptr;

    Banner *m_timeoutBanner = nullptr;
    Banner *m_errorBanner = nullptr;
    EmptyState *m_searchingState = nullptr;
    EmptyState *m_noResultsState = nullptr;
    EmptyState *m_nothingFoundState = nullptr;
    EmptyState *m_stoppedState = nullptr;

    // Downloads that were started here, with the row that shows a failure
    QHash<QString, QPersistentModelIndex> m_requestedTorrents;
    // Columns that are hidden only because the window is too small
    QSet<int> m_columnsWithoutRoom;
    bool m_isFittingColumns = false;
    bool m_isTimedOut = false;
    Status m_status = Status::Ready;
};

Q_DECLARE_METATYPE(SearchJobWidget::NameFilteringMode)
