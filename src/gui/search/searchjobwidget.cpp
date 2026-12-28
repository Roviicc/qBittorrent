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

#include "searchjobwidget.h"

#include <algorithm>

#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QUrl>

#include "base/global.h"
#include "base/logger.h"
#include "base/preferences.h"
#include "base/search/searchdownloadhandler.h"
#include "base/search/searchhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/utils/misc.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/design/emptystate.h"
#include "gui/design/feedback.h"
#include "gui/design/popover.h"
#include "gui/interfaces/iguiapplication.h"
#include "gui/lineedit.h"
#include "gui/uithememanager.h"
#include "searchresultdelegate.h"
#include "searchsortmodel.h"
#include "ui_searchjobwidget.h"

namespace
{
    const int NAME_MIN_WIDTH = 260;
    const int FILTER_WIDTH = 220;
    const int NARROW_WIDTH = 760;
    // The list fits its width to the window while only these columns are visible
    const QSet<int> DEFAULT_COLUMNS {SearchSortModel::NAME, SearchSortModel::SIZE, SearchSortModel::SEEDS
            , SearchSortModel::LEECHES, SearchSortModel::ENGINE_NAME, SearchSortModel::PUB_DATE, SearchSortModel::ACTION};

    QString statusText(const SearchJobWidget::Status st)
    {
        switch (st)
        {
        case SearchJobWidget::Status::Ready:
            break;
        case SearchJobWidget::Status::Ongoing:
            return SearchJobWidget::tr("Searching...");
        case SearchJobWidget::Status::Finished:
            return SearchJobWidget::tr("Search has finished");
        case SearchJobWidget::Status::Aborted:
            return SearchJobWidget::tr("Search aborted");
        case SearchJobWidget::Status::Error:
            return SearchJobWidget::tr("An error occurred during search...");
        case SearchJobWidget::Status::NoResults:
            return SearchJobWidget::tr("Search returned no results");
        }
        return {};
    }

    // The plugins report the errors of Python. The log has the full report.
    QString readableError(const QString &report)
    {
        static const QRegularExpression typePattern {uR"(^[\w.]*(Error|Exception|Timeout)\w*:\s*)"_s};
        static const QRegularExpression urlErrorPattern {uR"(^<urlopen error (?:\[Errno -?\d+\]\s*)?(.*)>$)"_s};

        QString result = report.trimmed().section(u'\n', -1).trimmed();
        result.remove(typePattern);
        result.replace(urlErrorPattern, uR"(\1)"_s);
        if (!result.isEmpty() && result.back().isLetterOrNumber())
            result += u'.';
        return result;
    }
}

using Utils::Misc::SizeUnit;

SearchJobWidget::SearchJobWidget(const QString &id, IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_nameFilteringMode {u"Search/FilteringMode"_s}
    , m_id {id}
    , m_ui {new Ui::SearchJobWidget}
{
    m_ui->setupUi(this);

    m_ui->resultsLbl->setFont(Design::font(Design::TextStyle::BodyMedium));

    m_lineEditSearchResultsFilter = new LineEdit(this);
    m_lineEditSearchResultsFilter->setProperty("search", true);
    m_lineEditSearchResultsFilter->setFixedHeight(Design::Size::CONTROL);
    m_lineEditSearchResultsFilter->setMinimumWidth(120);
    m_lineEditSearchResultsFilter->setPlaceholderText(tr("Filter search results..."));
    m_lineEditSearchResultsFilter->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_lineEditSearchResultsFilter, &QWidget::customContextMenuRequested, this, &SearchJobWidget::showFilterContextMenu);
    connect(m_lineEditSearchResultsFilter, &LineEdit::textUpdated, this, &SearchJobWidget::filterSearchResults);
    m_ui->toolbarLayout->insertWidget(m_ui->toolbarLayout->indexOf(m_ui->filterModeButton), m_lineEditSearchResultsFilter, 100);

    // Set Search results list model
    m_searchListModel = new QStandardItemModel(0, SearchSortModel::NB_SEARCH_COLUMNS, this);
    m_searchListModel->setHeaderData(SearchSortModel::NAME, Qt::Horizontal, tr("Name", "i.e: file name"));
    m_searchListModel->setHeaderData(SearchSortModel::SIZE, Qt::Horizontal, tr("Size", "i.e: file size"));
    m_searchListModel->setHeaderData(SearchSortModel::SEEDS, Qt::Horizontal, tr("Seeders", "i.e: Number of full sources"));
    m_searchListModel->setHeaderData(SearchSortModel::LEECHES, Qt::Horizontal, tr("Leechers", "i.e: Number of partial sources"));
    m_searchListModel->setHeaderData(SearchSortModel::ENGINE_NAME, Qt::Horizontal, tr("Engine"));
    m_searchListModel->setHeaderData(SearchSortModel::ENGINE_URL, Qt::Horizontal, tr("Engine URL"));
    m_searchListModel->setHeaderData(SearchSortModel::PUB_DATE, Qt::Horizontal, tr("Published On"));
    m_searchListModel->setHeaderData(SearchSortModel::ACTION, Qt::Horizontal, QString());
    // Set columns text alignment
    m_searchListModel->setHeaderData(SearchSortModel::SIZE, Qt::Horizontal, QVariant(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);
    m_searchListModel->setHeaderData(SearchSortModel::SEEDS, Qt::Horizontal, QVariant(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);
    m_searchListModel->setHeaderData(SearchSortModel::LEECHES, Qt::Horizontal, QVariant(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);

    m_proxyModel = new SearchSortModel(this);
    m_proxyModel->setDynamicSortFilter(true);
    m_proxyModel->setSourceModel(m_searchListModel);

    createFilterButtons();
    createStates();
    setNameFilteringMode(m_nameFilteringMode.get(NameFilteringMode::OnlyNames));
    updateSeedsFilter();
    updateSizeFilter();

    m_delegate = new SearchResultDelegate(m_ui->resultsBrowser);
    connect(m_delegate, &SearchResultDelegate::downloadRequested, this, [this](const QModelIndex &index) { downloadTorrent(index); });

    m_ui->resultsBrowser->setItemDelegate(m_delegate);
    m_ui->resultsBrowser->setModel(m_proxyModel);
    m_ui->resultsBrowser->setMouseTracking(true);
    m_ui->resultsBrowser->viewport()->installEventFilter(this);
    // The look of the buttons depends on the number of selected rows
    connect(m_ui->resultsBrowser->selectionModel(), &QItemSelectionModel::selectionChanged
            , m_ui->resultsBrowser->viewport(), qOverload<>(&QWidget::update));

    header()->setFirstSectionMovable(true);
    header()->setStretchLastSection(false);
    // The style shortens the text, with the correct font
    header()->setTextElideMode(Qt::ElideNone);
    header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    loadSettings();

    connect(header(), &QWidget::customContextMenuRequested, this, &SearchJobWidget::displayColumnHeaderMenu);
    connect(header(), &QHeaderView::sectionResized, this, &SearchJobWidget::saveSettings);
    connect(header(), &QHeaderView::sectionMoved, this, [this]
    {
        // The button stays at the end of the row
        if (const int visualIndex = header()->visualIndex(SearchSortModel::ACTION); visualIndex != (header()->count() - 1))
            header()->moveSection(visualIndex, (header()->count() - 1));
        else
            saveSettings();
    });
    connect(header(), &QHeaderView::sortIndicatorChanged, this, &SearchJobWidget::saveSettings);

    connect(m_ui->resultsBrowser, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &index)
    {
        // The button already works with the first click
        if (index.column() != SearchSortModel::ACTION)
            downloadTorrent(index);
    });

    connect(app->addTorrentManager(), &GUIAddTorrentManager::addTorrentFailed, this, &SearchJobWidget::handleAddTorrentFailed);
    connect(app->addTorrentManager(), &GUIAddTorrentManager::torrentAdded, this, [this](const QString &source)
    {
        m_requestedTorrents.remove(source);
    });
    connect(UIThemeManager::instance(), &UIThemeManager::themeChanged, this, &SearchJobWidget::updatePage);

    updateResultsCount();
}

SearchJobWidget::SearchJobWidget(const QString &id, const QString &searchPattern
        , const QList<SearchResult> &searchResults, IGUIApplication *app, QWidget *parent)
    : SearchJobWidget(id, app, parent)
{
    m_searchPattern = searchPattern;
    m_proxyModel->setNameFilter(m_searchPattern);

    appendSearchResults(searchResults);
}

SearchJobWidget::SearchJobWidget(const QString &id, SearchHandler *searchHandler, IGUIApplication *app, QWidget *parent)
    : SearchJobWidget(id, app, parent)
{
    assignSearchHandler(searchHandler);
}

SearchJobWidget::~SearchJobWidget()
{
    saveSettings();
    delete m_ui;
}

QString SearchJobWidget::id() const
{
    return m_id;
}

QString SearchJobWidget::searchPattern() const
{
    return m_searchPattern;
}

QList<SearchResult> SearchJobWidget::searchResults() const
{
    return m_searchResults;
}

QHeaderView *SearchJobWidget::header() const
{
    return m_ui->resultsBrowser->header();
}

SearchJobWidget::Status SearchJobWidget::status() const
{
    return m_status;
}

int SearchJobWidget::visibleResultsCount() const
{
    return m_proxyModel->rowCount();
}

int SearchJobWidget::totalResultsCount() const
{
    return m_searchListModel->rowCount();
}

LineEdit *SearchJobWidget::lineEditSearchResultsFilter() const
{
    return m_lineEditSearchResultsFilter;
}

void SearchJobWidget::assignSearchHandler(SearchHandler *searchHandler)
{
    Q_ASSERT(searchHandler);
    if (!searchHandler) [[unlikely]]
        return;

    m_searchResults.clear();
    m_searchListModel->removeRows(0, m_searchListModel->rowCount());
    delete m_searchHandler;

    m_searchHandler = searchHandler;
    m_searchHandler->setParent(this);
    connect(m_searchHandler, &SearchHandler::newSearchResults, this, &SearchJobWidget::appendSearchResults);
    connect(m_searchHandler, &SearchHandler::searchFinished, this, &SearchJobWidget::searchFinished);
    connect(m_searchHandler, &SearchHandler::searchFailed, this, &SearchJobWidget::searchFailed);

    m_searchPattern = m_searchHandler->pattern();
    m_usedPlugins = m_searchHandler->usedPlugins();
    m_errorMessage.clear();
    m_isTimedOut = false;

    m_proxyModel->setNameFilter(m_searchPattern);

    setStatus(Status::Ongoing);
    updateResultsCount();
}

void SearchJobWidget::cancelSearch()
{
    if (!m_searchHandler)
        return;

    m_searchHandler->cancelSearch();
    setStatus(Status::Aborted);
}

void SearchJobWidget::downloadTorrents(const AddTorrentOption option)
{
    const QModelIndexList rows = m_ui->resultsBrowser->selectionModel()->selectedRows();
    for (const QModelIndex &rowIndex : rows)
        downloadTorrent(rowIndex, option);
}

void SearchJobWidget::openTorrentPages()
{
    const QModelIndexList rows = m_ui->resultsBrowser->selectionModel()->selectedRows();
    qsizetype emptyLinkCount = 0;
    qsizetype badLinkCount = 0;
    QString warningEntryName;
    for (const QModelIndex &rowIndex : rows)
    {
        const QString entryName = m_proxyModel->index(rowIndex.row(), SearchSortModel::NAME).data().toString();
        const QString descrLink = m_proxyModel->index(rowIndex.row(), SearchSortModel::DESC_LINK).data().toString();

        const QUrl descrLinkURL {descrLink};
        if (descrLinkURL.isEmpty()) [[unlikely]]
        {
            if (warningEntryName.isEmpty())
                warningEntryName = entryName;
            ++emptyLinkCount;
        }
        else if (descrLinkURL.isLocalFile()) [[unlikely]]
        {
            if (badLinkCount == 0)
                warningEntryName = entryName;
            ++badLinkCount;

            LogMsg(tr("Blocked opening search result description page URL. URL pointing to local file might be malicious behaviour. Name: \"%1\". URL: \"%2\".")
                    .arg(entryName, descrLink), Log::WARNING);
        }
        else [[likely]]
        {
            QDesktopServices::openUrl(descrLinkURL);
        }
    }

    if (badLinkCount > 0)
    {
        QString message = tr("Blocked opening search result description page URL. The following result URL is pointing to local file and it may be malicious behaviour:\n%1").arg(warningEntryName);
        if (badLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more results with the same issue.").arg(badLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
    else if (emptyLinkCount > 0)
    {
        QString message = tr("Entry \"%1\" has no description page URL provided.").arg(warningEntryName);
        if (emptyLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more entries with the same issue.").arg(emptyLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
}

void SearchJobWidget::copyTorrentURLs() const
{
    copyField(SearchSortModel::DESC_LINK);
}

void SearchJobWidget::copyTorrentDownloadLinks() const
{
    copyField(SearchSortModel::DL_LINK);
}

void SearchJobWidget::copyTorrentNames() const
{
    copyField(SearchSortModel::NAME);
}

void SearchJobWidget::copyField(const int column) const
{
    const QModelIndexList rows {m_ui->resultsBrowser->selectionModel()->selectedRows()};
    QStringList list;

    for (const QModelIndex &rowIndex : rows)
    {
        const QString field = m_proxyModel->data(
            m_proxyModel->index(rowIndex.row(), column)).toString();
        if (!field.isEmpty())
            list << field;
    }

    if (!list.empty())
        QApplication::clipboard()->setText(list.join(u'\n'));
}

void SearchJobWidget::setStatus(const Status value)
{
    if (m_status == value)
        return;

    m_status = value;
    setStatusTip(statusText(value));
    updatePage();
    emit statusChanged();
}

void SearchJobWidget::downloadTorrent(const QModelIndex &rowIndex, const AddTorrentOption option)
{
    const QString torrentUrl = rowIndex.siblingAtColumn(SearchSortModel::DL_LINK).data().toString();
    const QString engineName = rowIndex.siblingAtColumn(SearchSortModel::ENGINE_NAME).data(SearchSortModel::UnderlyingDataRole).toString();

    // The rows can move or go away while the torrent file is downloaded
    const QPersistentModelIndex nameIndex {m_proxyModel->mapToSource(rowIndex.siblingAtColumn(SearchSortModel::NAME))};
    if (nameIndex.data(SearchSortModel::DownloadingRole).toBool())
        return;

    setRowData(nameIndex, SearchSortModel::ErrorRole, {});
    setRowData(nameIndex, SearchSortModel::VisitedRole, true);

    if (torrentUrl.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        addTorrentToSession(torrentUrl, nameIndex, option);
        return;
    }

    setRowData(nameIndex, SearchSortModel::DownloadingRole, true);
    SearchDownloadHandler *downloadHandler = SearchPluginManager::instance()->downloadTorrent(engineName, torrentUrl);
    connect(downloadHandler, &SearchDownloadHandler::downloadFinished, this
        , [this, downloadHandler, nameIndex, option](const QString &source, const QString &errorMessage)
    {
        downloadHandler->deleteLater();
        setRowData(nameIndex, SearchSortModel::DownloadingRole, false);
        if (source.isEmpty())
        {
            setRowData(nameIndex, SearchSortModel::ErrorRole
                    , tr("Could not download this torrent. %1", "%1 is the reason").arg(readableError(errorMessage)).trimmed());
            return;
        }

        addTorrentToSession(source, nameIndex, option);
    });
}

void SearchJobWidget::addTorrentToSession(const QString &source, const QPersistentModelIndex &nameIndex, const AddTorrentOption option)
{
    m_requestedTorrents.insert(source, nameIndex);
    app()->addTorrentManager()->addTorrent(source, {}, option);
}

void SearchJobWidget::handleAddTorrentFailed(const QString &source, const QString &reason)
{
    const auto iter = m_requestedTorrents.constFind(source);
    if (iter == m_requestedTorrents.cend())
        return;

    setRowData(iter.value(), SearchSortModel::ErrorRole, tr("Could not download this torrent. %1", "%1 is the reason").arg(reason));
    m_requestedTorrents.erase(iter);
}

void SearchJobWidget::setRowData(const QPersistentModelIndex &nameIndex, const int role, const QVariant &value)
{
    if (!nameIndex.isValid())
        return;

    // The list must not be sorted again for a change that is not part of the order
    m_proxyModel->setDynamicSortFilter(false);
    m_searchListModel->setData(nameIndex, value, role);
    if (role == SearchSortModel::ErrorRole)
        m_searchListModel->setData(nameIndex, (value.isValid() ? value : nameIndex.data()), Qt::ToolTipRole);
    m_proxyModel->setDynamicSortFilter(true);
    m_ui->resultsBrowser->viewport()->update();
}

void SearchJobWidget::createStates()
{
    m_timeoutBanner = new Banner(Banner::Type::Warning, this);
    m_timeoutBanner->setText(tr("Search stopped after 3 minutes. The results so far are kept."));
    connect(m_timeoutBanner->addButton(tr("Search again")), &QPushButton::clicked, this, &SearchJobWidget::searchAgainRequested);
    m_errorBanner = new Banner(Banner::Type::Error, this);
    connect(m_errorBanner->addButton(tr("Search again")), &QPushButton::clicked, this, &SearchJobWidget::searchAgainRequested);
    m_ui->bannersLayout->addWidget(m_timeoutBanner);
    m_ui->bannersLayout->addWidget(m_errorBanner);

    m_searchingState = new EmptyState(u"refresh"_s, this);
    m_searchingState->setTitle(tr("Searching..."));

    m_noResultsState = new EmptyState(u"search"_s, this);
    connect(m_noResultsState->addButton({}, tr("Search plugins...")), &QPushButton::clicked, this, &SearchJobWidget::pluginsRequested);

    m_nothingFoundState = new EmptyState(u"search"_s, this);
    connect(m_nothingFoundState->addButton({}, tr("Clear filter")), &QPushButton::clicked, this, &SearchJobWidget::resetFilters);

    m_stoppedState = new EmptyState(u"search"_s, this);
    connect(m_stoppedState->addButton({}, tr("Search again")), &QPushButton::clicked, this, &SearchJobWidget::searchAgainRequested);

    for (EmptyState *state : {m_searchingState, m_noResultsState, m_nothingFoundState, m_stoppedState})
        m_ui->stack->addWidget(state);
}

void SearchJobWidget::updatePage()
{
    const int totalCount = totalResultsCount();
    const bool hasResults = (totalCount > 0);
    const bool isOngoing = (m_status == Status::Ongoing);

    m_timeoutBanner->setVisible(hasResults && m_isTimedOut && (m_status == Status::Aborted));
    m_errorBanner->setText(u"%1 %2"_s.arg(tr("An error occurred during search..."), m_errorMessage).trimmed());
    m_errorBanner->setVisible(hasResults && (m_status == Status::Error));
    m_ui->bannersArea->setVisible(m_timeoutBanner->isVisibleTo(m_ui->bannersArea) || m_errorBanner->isVisibleTo(m_ui->bannersArea));

    for (QWidget *widget : std::initializer_list<QWidget *> {m_lineEditSearchResultsFilter, m_ui->filterModeButton, m_ui->seedsButton, m_ui->sizeButton})
        widget->setVisible(hasResults);
    updateToolbar();

    if (hasResults && (visibleResultsCount() > 0))
    {
        m_ui->stack->setCurrentWidget(m_ui->resultsPage);
    }
    else if (hasResults)
    {
        const QString filter = m_lineEditSearchResultsFilter->text();
        m_nothingFoundState->setTitle(filter.isEmpty() ? tr("The filters hide all results") : tr("No results match “%1”.").arg(filter));
        m_ui->stack->setCurrentWidget(m_nothingFoundState);
    }
    else if (isOngoing)
    {
        m_ui->stack->setCurrentWidget(m_searchingState);
    }
    else if (m_status == Status::NoResults)
    {
        QStringList names;
        for (const QString &plugin : asConst(m_usedPlugins))
            names.append(SearchPluginManager::instance()->pluginFullName(plugin));
        names.sort(Qt::CaseInsensitive);
        m_noResultsState->setTitle(tr("No results for “%1”.").arg(m_searchPattern));
        m_noResultsState->setText(names.isEmpty() ? QString() : tr("Asked: %1.", "%1 is a list of search engines").arg(names.join(u", ")));
        m_ui->stack->setCurrentWidget(m_noResultsState);
    }
    else
    {
        m_stoppedState->setIcon((m_status == Status::Error) ? u"warning"_s : u"search"_s);
        if (m_status == Status::Ready)
        {
            m_stoppedState->setTitle(m_searchPattern);
            m_stoppedState->setText(tr("The results of this search were not saved."));
        }
        else
        {
            m_stoppedState->setTitle(m_isTimedOut ? tr("Search stopped after 3 minutes.") : statusText(m_status));
            m_stoppedState->setText(m_errorMessage);
        }
        m_ui->stack->setCurrentWidget(m_stoppedState);
    }
}

void SearchJobWidget::updateToolbar()
{
    const bool hasResults = (totalResultsCount() > 0);
    const bool isOngoing = (m_status == Status::Ongoing);
    const bool isNarrow = (width() < NARROW_WIDTH);
    const bool showStatus = hasResults && (isOngoing || ((m_status == Status::Aborted) && !m_isTimedOut));

    m_ui->resultsLbl->setVisible(hasResults && !isNarrow);
    m_ui->statusIcon->setVisible(hasResults && isOngoing);
    if (isOngoing)
        m_ui->statusIcon->setPixmap(Design::icon(u"refresh"_s).pixmap(QSize(Design::Size::ICON, Design::Size::ICON), devicePixelRatio()));
    m_ui->statusLbl->setText(statusText(m_status));
    m_ui->statusLbl->setVisible(showStatus && !isNarrow);
    m_lineEditSearchResultsFilter->setMaximumWidth(isNarrow ? QWIDGETSIZE_MAX : FILTER_WIDTH);
    m_ui->toolbarLayout->setContentsMargins(16, (hasResults ? 12 : 0), 12, (hasResults ? 4 : 0));
}

void SearchJobWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateToolbar();
}

bool SearchJobWidget::eventFilter(QObject *object, QEvent *event)
{
    if ((object == m_ui->resultsBrowser->viewport()) && (event->type() == QEvent::Resize))
        QMetaObject::invokeMethod(this, &SearchJobWidget::fitColumns, Qt::QueuedConnection);
    return QWidget::eventFilter(object, event);
}

void SearchJobWidget::updateResultsCount()
{
    const int totalResults = m_searchListModel->rowCount();
    const int filteredResults = m_proxyModel->rowCount();
    m_ui->resultsLbl->setText(tr("Results (showing <i>%1</i> out of <i>%2</i>):", "i.e: Search results")
            .remove(u"<i>"_s).remove(u"</i>"_s)
            .arg(filteredResults).arg(totalResults));

    updatePage();
    emit resultsCountUpdated();
}

void SearchJobWidget::setNameFilteringMode(const NameFilteringMode mode)
{
    m_proxyModel->enableNameFilter(mode == NameFilteringMode::OnlyNames);
    m_nameFilteringMode = mode;
    m_ui->filterModeButton->setText((mode == NameFilteringMode::OnlyNames) ? tr("Torrent names only") : tr("Everywhere"));

    updateResultsCount();
}

void SearchJobWidget::updateSeedsFilter()
{
    m_proxyModel->setSeedsFilter(m_minSeeds->value(), m_maxSeeds->value());
    m_ui->seedsButton->setText(tr("Seeds: %1 to %2").arg(QString::number(m_minSeeds->value()), m_maxSeeds->text()));

    updateResultsCount();
}

void SearchJobWidget::updateSizeFilter()
{
    m_proxyModel->setSizeFilter(sizeInBytes(m_minSize->value(), static_cast<SizeUnit>(m_minSizeUnit->currentIndex()))
        , sizeInBytes(m_maxSize->value(), static_cast<SizeUnit>(m_maxSizeUnit->currentIndex())));

    const auto sizeText = [](const QDoubleSpinBox *size, const QComboBox *unit)
    {
        return (size->value() > 0) ? u"%1 %2"_s.arg(QLocale().toString(size->value(), 'g', 6), unit->currentText()) : size->text();
    };
    const QString minSize = (m_minSize->value() > 0) ? sizeText(m_minSize, m_minSizeUnit) : u"0"_s;
    m_ui->sizeButton->setText(tr("Size: %1 to %2").arg(minSize, sizeText(m_maxSize, m_maxSizeUnit)));

    updateResultsCount();
}

void SearchJobWidget::resetFilters()
{
    m_lineEditSearchResultsFilter->clear();
    filterSearchResults({});
    m_minSeeds->setValue(0);
    m_maxSeeds->setValue(0);
    m_minSize->setValue(0);
    m_maxSize->setValue(0);
    setNameFilteringMode(NameFilteringMode::Everywhere);
}

void SearchJobWidget::createFilterButtons()
{
    // Where the words of the search must be
    auto *modeMenu = new QMenu(this);
    auto *modeGroup = new QActionGroup(this);
    for (const NameFilteringMode mode : {NameFilteringMode::OnlyNames, NameFilteringMode::Everywhere})
    {
        QAction *action = modeMenu->addAction((mode == NameFilteringMode::OnlyNames) ? tr("Torrent names only") : tr("Everywhere"));
        action->setCheckable(true);
        action->setData(QVariant::fromValue(mode));
        modeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, mode] { setNameFilteringMode(mode); });
    }
    connect(modeMenu, &QMenu::aboutToShow, this, [this, modeGroup]
    {
        for (QAction *action : asConst(modeGroup->actions()))
            action->setChecked(action->data().value<NameFilteringMode>() == m_nameFilteringMode.get(NameFilteringMode::OnlyNames));
    });
    // Without the property "menu", because the picture of the button has no arrow
    connect(m_ui->filterModeButton, &QPushButton::clicked, this, [this, modeMenu]
    {
        modeMenu->popup(m_ui->filterModeButton->mapToGlobal(QPoint(0, (m_ui->filterModeButton->height() + 4))));
    });

    const auto createPopover = [this](QPushButton *button, const QString &title, const QList<QWidget *> &from, const QList<QWidget *> &to)
    {
        auto *popover = new Popover(this);
        popover->setAccessibleName(title);
        auto *layout = new QGridLayout(popover);
        layout->setContentsMargins(16, 16, 16, 16);
        layout->setHorizontalSpacing(8);
        layout->setVerticalSpacing(8);

        const auto addRow = [popover, layout](const int row, const QString &text, const QList<QWidget *> &widgets)
        {
            auto *label = new QLabel(text, popover);
            label->setProperty("textStyle", u"field"_s);
            label->setBuddy(widgets.first());
            layout->addWidget(label, row, 0, 1, widgets.size());
            for (int column = 0; column < widgets.size(); ++column)
                layout->addWidget(widgets[column], (row + 1), column);
        };
        addRow(0, from.first()->toolTip(), from);
        addRow(2, to.first()->toolTip(), to);

        connect(button, &QPushButton::clicked, popover, [popover, button, field = qobject_cast<QAbstractSpinBox *>(from.first())]
        {
            popover->popup(button, Qt::BottomEdge);
            field->setFocus();
            field->selectAll();
        });
    };

    m_minSeeds = new QSpinBox(this);
    m_minSeeds->setMaximum(1000);
    m_minSeeds->setToolTip(tr("Minimum number of seeds"));
    m_maxSeeds = new QSpinBox(this);
    m_maxSeeds->setMaximum(1000);
    m_maxSeeds->setToolTip(tr("Maximum number of seeds"));
    m_maxSeeds->setSpecialValueText(u"∞"_s);
    createPopover(m_ui->seedsButton, tr("Seeds:"), {m_minSeeds}, {m_maxSeeds});

    const auto createUnitBox = [this](const SizeUnit unit)
    {
        auto *box = new QComboBox(this);
        box->setAccessibleName(tr("Size:"));
        for (const SizeUnit item : {SizeUnit::Byte, SizeUnit::KibiByte, SizeUnit::MebiByte, SizeUnit::GibiByte
                , SizeUnit::TebiByte, SizeUnit::PebiByte, SizeUnit::ExbiByte})
        {
            box->addItem(Utils::Misc::unitString(item));
        }
        box->setCurrentIndex(static_cast<int>(unit));
        return box;
    };
    m_minSize = new QDoubleSpinBox(this);
    m_minSize->setMaximum(1000);
    m_minSize->setToolTip(tr("Minimum torrent size"));
    m_minSizeUnit = createUnitBox(SizeUnit::MebiByte);
    m_maxSize = new QDoubleSpinBox(this);
    m_maxSize->setMaximum(1000);
    m_maxSize->setToolTip(tr("Maximum torrent size"));
    m_maxSize->setSpecialValueText(u"∞"_s);
    m_maxSizeUnit = createUnitBox(SizeUnit::GibiByte);
    createPopover(m_ui->sizeButton, tr("Size:"), {m_minSize, m_minSizeUnit}, {m_maxSize, m_maxSizeUnit});

    for (const QSpinBox *box : {m_minSeeds, m_maxSeeds})
        connect(box, &QSpinBox::valueChanged, this, &SearchJobWidget::updateSeedsFilter);
    for (const QDoubleSpinBox *box : {m_minSize, m_maxSize})
        connect(box, &QDoubleSpinBox::valueChanged, this, &SearchJobWidget::updateSizeFilter);
    for (const QComboBox *box : {m_minSizeUnit, m_maxSizeUnit})
        connect(box, &QComboBox::currentIndexChanged, this, &SearchJobWidget::updateSizeFilter);
}

void SearchJobWidget::filterSearchResults(const QString &name)
{
    const QString pattern = (Preferences::instance()->getRegexAsFilteringPatternForSearchJob()
        ? name : Utils::String::wildcardToRegexPattern(name));
    m_proxyModel->setFilterRegularExpression(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption));
    updateResultsCount();
}

void SearchJobWidget::showFilterContextMenu()
{
    const Preferences *pref = Preferences::instance();

    QMenu *menu = m_lineEditSearchResultsFilter->createStandardContextMenu();
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addSeparator();

    QAction *useRegexAct = menu->addAction(tr("Use regular expressions"));
    useRegexAct->setCheckable(true);
    useRegexAct->setChecked(pref->getRegexAsFilteringPatternForSearchJob());
    connect(useRegexAct, &QAction::toggled, pref, &Preferences::setRegexAsFilteringPatternForSearchJob);
    connect(useRegexAct, &QAction::toggled, this, [this]() { filterSearchResults(m_lineEditSearchResultsFilter->text()); });

    menu->popup(QCursor::pos());
}

void SearchJobWidget::contextMenuEvent(QContextMenuEvent *event)
{
    if (!m_ui->resultsBrowser->underMouse() && !m_ui->resultsBrowser->hasFocus())
        return;
    if (!m_ui->resultsBrowser->selectionModel()->hasSelection())
        return;

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(Design::icon(u"plus"_s)
        , tr("Open download window"), this, [this]() { downloadTorrents(AddTorrentOption::ShowDialog); });
    menu->addAction(Design::icon(u"download"_s)
        , tr("Download"), this, [this]() { downloadTorrents(AddTorrentOption::SkipDialog); });
    menu->addSeparator();
    menu->addAction(Design::icon(u"external-link"_s), tr("Open description page")
        , this, &SearchJobWidget::openTorrentPages);

    QMenu *copySubMenu = menu->addMenu(
        Design::icon(u"copy"_s), tr("Copy"));

    copySubMenu->addAction(Design::icon(u"file-text"_s), tr("Name")
        , this, &SearchJobWidget::copyTorrentNames);
    copySubMenu->addAction(Design::icon(u"link"_s), tr("Download link")
        , this, &SearchJobWidget::copyTorrentDownloadLinks);
    copySubMenu->addAction(Design::icon(u"globe"_s), tr("Description page URL")
        , this, &SearchJobWidget::copyTorrentURLs);

    menu->popup(event->globalPos());
}

void SearchJobWidget::loadSettings()
{
    if (!header()->restoreState(Preferences::instance()->getSearchTabHeaderState()))
    {
        header()->resizeSection(SearchSortModel::SIZE, 92);
        header()->resizeSection(SearchSortModel::SEEDS, 88);
        header()->resizeSection(SearchSortModel::LEECHES, 88);
        header()->resizeSection(SearchSortModel::ENGINE_NAME, 152);
        header()->resizeSection(SearchSortModel::ENGINE_URL, 200);
        header()->resizeSection(SearchSortModel::PUB_DATE, 110);
        m_ui->resultsBrowser->hideColumn(SearchSortModel::ENGINE_URL);
        m_ui->resultsBrowser->sortByColumn(SearchSortModel::SEEDS, Qt::DescendingOrder);
    }

    m_ui->resultsBrowser->hideColumn(SearchSortModel::DL_LINK);
    m_ui->resultsBrowser->hideColumn(SearchSortModel::DESC_LINK);
    m_ui->resultsBrowser->showColumn(SearchSortModel::ACTION);
    header()->setMinimumSectionSize(40);
    header()->setSectionResizeMode(SearchSortModel::ACTION, QHeaderView::Fixed);
    header()->resizeSection(SearchSortModel::ACTION, m_delegate->buttonColumnWidth());
    header()->setContextMenuPolicy(Qt::CustomContextMenu);

    // Ensure that at least one column is visible at all times
    if (visibleColumnsCount() == 0)
        m_ui->resultsBrowser->setColumnHidden(SearchSortModel::NAME, false);
    // To also mitigate the above issue, we have to resize each column when
    // its size is 0, because explicitly 'showing' the column isn't enough
    // in the above scenario.
    for (int i = 0; i < SearchSortModel::DL_LINK; ++i)
    {
        if ((m_ui->resultsBrowser->columnWidth(i) <= 0) && !m_ui->resultsBrowser->isColumnHidden(i))
            m_ui->resultsBrowser->resizeColumnToContents(i);
    }
}

void SearchJobWidget::saveSettings()
{
    if (m_isFittingColumns)
        return;

    // A column that has no room now is still a visible column in the settings
    m_isFittingColumns = true;
    for (const int column : asConst(m_columnsWithoutRoom))
        m_ui->resultsBrowser->setColumnHidden(column, false);
    Preferences::instance()->setSearchTabHeaderState(header()->saveState());
    for (const int column : asConst(m_columnsWithoutRoom))
        m_ui->resultsBrowser->setColumnHidden(column, true);
    m_isFittingColumns = false;
}

bool SearchJobWidget::isColumnShown(const int column) const
{
    return !m_ui->resultsBrowser->isColumnHidden(column) || m_columnsWithoutRoom.contains(column);
}

void SearchJobWidget::setColumnShown(const int column, const bool shown)
{
    m_columnsWithoutRoom.remove(column);
    m_ui->resultsBrowser->setColumnHidden(column, !shown);
    if (shown && (m_ui->resultsBrowser->columnWidth(column) <= 5))
        m_ui->resultsBrowser->resizeColumnToContents(column);

    saveSettings();
    fitColumns();
}

void SearchJobWidget::fitColumns()
{
    if (m_isFittingColumns)
        return;

    QList<int> shownColumns;
    for (int i = 0; i < SearchSortModel::NB_SEARCH_COLUMNS; ++i)
    {
        if (isColumnShown(i))
            shownColumns.append(i);
    }

    // With other columns the user arranges the widths and can scroll sideways
    const bool canFit = shownColumns.contains(SearchSortModel::NAME)
            && std::ranges::all_of(shownColumns, [](const int column) { return DEFAULT_COLUMNS.contains(column); });
    QTreeView *view = m_ui->resultsBrowser;

    m_isFittingColumns = true;
    int neededWidth = NAME_MIN_WIDTH;
    QSet<int> columnsWithoutRoom;
    if (canFit)
    {
        // A hidden section has no size, so it must be visible to be measured
        for (const int column : asConst(m_columnsWithoutRoom))
            view->setColumnHidden(column, false);
        for (const int column : asConst(shownColumns))
            neededWidth += (column == SearchSortModel::NAME) ? 0 : view->columnWidth(column);

        for (const int column : {SearchSortModel::PUB_DATE, SearchSortModel::ENGINE_NAME, SearchSortModel::LEECHES, SearchSortModel::SIZE})
        {
            if (neededWidth <= view->viewport()->width())
                break;
            if (!shownColumns.contains(column))
                continue;
            neededWidth -= view->columnWidth(column);
            columnsWithoutRoom.insert(column);
        }
    }

    for (const int column : asConst(shownColumns))
        view->setColumnHidden(column, columnsWithoutRoom.contains(column));
    m_columnsWithoutRoom = columnsWithoutRoom;

    if (canFit)
        view->setColumnWidth(SearchSortModel::NAME, (NAME_MIN_WIDTH + qMax(0, (view->viewport()->width() - neededWidth))));
    m_isFittingColumns = false;
}

int SearchJobWidget::visibleColumnsCount() const
{
    int count = 0;
    for (int i = 0; i < SearchSortModel::DL_LINK; ++i)
    {
        if (isColumnShown(i))
            ++count;
    }

    return count;
}

void SearchJobWidget::displayColumnHeaderMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setTitle(tr("Column visibility"));
    menu->setToolTipsVisible(true);

    for (int i = 0; i < SearchSortModel::DL_LINK; ++i)
    {
        const auto columnName = m_searchListModel->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
        QAction *action = menu->addAction(columnName, this, [this, i](const bool checked)
        {
            if (checked || (visibleColumnsCount() > 1))
                setColumnShown(i, checked);
        });
        action->setCheckable(true);
        action->setChecked(isColumnShown(i));
    }

    menu->addSeparator();
    QAction *resizeAction = menu->addAction(tr("Resize columns"), this, [this]()
    {
        for (int i = 0; i < SearchSortModel::DL_LINK; ++i)
        {
            if (!m_ui->resultsBrowser->isColumnHidden(i))
                m_ui->resultsBrowser->resizeColumnToContents(i);
        }
        saveSettings();
        fitColumns();
    });
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}

void SearchJobWidget::searchFinished(const bool cancelled)
{
    m_isTimedOut = m_searchHandler->isTimedOut();
    if (cancelled)
        setStatus(Status::Aborted);
    else if (totalResultsCount() == 0)
        setStatus(Status::NoResults);
    else
        setStatus(Status::Finished);
}

void SearchJobWidget::searchFailed(const QString &errorMessage)
{
    m_errorMessage = readableError(errorMessage);
    setStatus(Status::Error);
}

void SearchJobWidget::appendSearchResults(const QList<SearchResult> &results)
{
    for (const SearchResult &result : results)
    {
        // Add item to search result list
        int row = m_searchListModel->rowCount();
        m_searchListModel->insertRow(row);

        const auto setModelData = [this, row] (const int column, const QString &displayData
                , const QVariant &underlyingData, const Qt::Alignment textAlignmentData = {})
        {
            const QMap<int, QVariant> data =
            {
                {Qt::DisplayRole, displayData},
                {SearchSortModel::UnderlyingDataRole, underlyingData},
                {Qt::TextAlignmentRole, QVariant {textAlignmentData}}
            };
            m_searchListModel->setItemData(m_searchListModel->index(row, column), data);
        };

        setModelData(SearchSortModel::NAME, result.fileName, result.fileName);
        setModelData(SearchSortModel::DL_LINK, result.fileUrl, result.fileUrl);
        setModelData(SearchSortModel::ENGINE_NAME, result.engineFullName, result.engineName);
        setModelData(SearchSortModel::ENGINE_URL, result.siteUrl, result.siteUrl);
        setModelData(SearchSortModel::DESC_LINK, result.descrLink, result.descrLink);
        setModelData(SearchSortModel::SIZE, Utils::Misc::friendlyUnit(result.fileSize), result.fileSize, (Qt::AlignRight | Qt::AlignVCenter));
        setModelData(SearchSortModel::SEEDS, QString::number(result.nbSeeders), result.nbSeeders, (Qt::AlignRight | Qt::AlignVCenter));
        setModelData(SearchSortModel::LEECHES, QString::number(result.nbLeechers), result.nbLeechers, (Qt::AlignRight | Qt::AlignVCenter));
        const QDateTime pubDate = result.pubDate.toLocalTime();
        setModelData(SearchSortModel::PUB_DATE, QLocale().toString(pubDate.date(), QLocale::ShortFormat), result.pubDate);
        m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::PUB_DATE), QLocale().toString(pubDate, QLocale::ShortFormat), Qt::ToolTipRole);
        m_searchListModel->setData(m_searchListModel->index(row, SearchSortModel::NAME), result.fileName, Qt::ToolTipRole);
    }

    m_searchResults.append(results);
    updateResultsCount();
}

void SearchJobWidget::keyPressEvent(QKeyEvent *event)
{
    switch (event->key())
    {
    case Qt::Key_Enter:
    case Qt::Key_Return:
        if (m_ui->resultsBrowser->hasFocus())
            downloadTorrents();
        break;
    default:
        QWidget::keyPressEvent(event);
    }
}
