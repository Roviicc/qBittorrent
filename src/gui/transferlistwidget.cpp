/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2026  Vladimir Golovnev <glassez@yandex.ru>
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

#include "transferlistwidget.h"

#include <algorithm>

#include <QClipboard>
#include <QDebug>
#include <QFileDialog>
#include <QHeaderView>
#include <QList>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QSet>
#include <QShortcut>
#include <QWheelEvent>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/trackerentrystatus.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/torrentfilter.h"
#include "base/utils/compare.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "autoexpandabledialog.h"
#include "deletionconfirmationdialog.h"
#include "design/feedback.h"
#include "interfaces/iguiapplication.h"
#include "mainwindow.h"
#include "optionsdialog.h"
#include "previewselectdialog.h"
#include "setlocationdialog.h"
#include "speedlimitdialog.h"
#include "torrentcategorydialog.h"
#include "torrentcontentlayoutdialog.h"
#include "torrentcreatordialog.h"
#include "torrentoptionsdialog.h"
#include "trackerentriesdialog.h"
#include "transferlistdelegate.h"
#include "transferlistheader.h"
#include "transferlistsortmodel.h"
#include "tristateaction.h"
#include "uithememanager.h"
#include "utils.h"
#include "utils/keysequence.h"

#ifdef Q_OS_MACOS
#include "macosshiftclickhandler.h"
#include "macutilities.h"
#endif

namespace
{
    const int NAME_MIN_WIDTH = 210;

    const QList<int> DEFAULT_COLUMNS
    {
        TransferListModel::TR_NAME,
        TransferListModel::TR_PROGRESS,
        TransferListModel::TR_STATUS,
        TransferListModel::TR_DLSPEED,
        TransferListModel::TR_UPSPEED,
        TransferListModel::TR_ETA,
        TransferListModel::TR_SIZE
    };

    QList<BitTorrent::TorrentID> extractIDs(const QList<BitTorrent::Torrent *> &torrents)
    {
        QList<BitTorrent::TorrentID> torrentIDs;
        torrentIDs.reserve(torrents.size());
        for (const BitTorrent::Torrent *torrent : torrents)
            torrentIDs << torrent->id();
        return torrentIDs;
    }

    bool torrentContainsPreviewableFiles(const BitTorrent::Torrent *const torrent)
    {
        if (!torrent->hasMetadata())
            return false;

        for (const Path &filePath : asConst(torrent->filePaths()))
        {
            if (Utils::Misc::isPreviewable(filePath))
                return true;
        }

        return false;
    }

    QList<BitTorrent::TorrentID> toTorrentIDs(const QList<BitTorrent::Torrent *> &torrents)
    {
        QList<BitTorrent::TorrentID> ids;
        ids.reserve(torrents.size());
        for (const BitTorrent::Torrent *torrent : torrents)
            ids.append(torrent->id());
        return ids;
    }
}

TransferListWidget::TransferListWidget(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_listModel {new TransferListModel(this)}
    , m_sortFilterModel {new TransferListSortModel(this)}
    , m_delegate {new TransferListDelegate(this)}
    , m_header {new TransferListHeader(this)}
    , m_storeCompact {u"GUI/TransferList/CompactRows"_s}
{
    setHeader(m_header);

    // Load settings
    const bool columnLoaded = loadSettings();

    // Create and apply delegate
    m_delegate->setCompact(m_storeCompact.get(false));
    setItemDelegate(m_delegate);

    m_sortFilterModel->setDynamicSortFilter(true);
    m_sortFilterModel->setSourceModel(m_listModel);
    m_sortFilterModel->setFilterKeyColumn(TransferListModel::TR_NAME);
    m_sortFilterModel->setFilterRole(Qt::DisplayRole);
    m_sortFilterModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_sortFilterModel->setSortRole(TransferListModel::UnderlyingDataRole);
    setModel(m_sortFilterModel);

    // Visual settings
    setFrameShape(QFrame::NoFrame);
    setUniformRowHeights(true);
    setRootIsDecorated(false);
    setAllColumnsShowFocus(true);
    setSortingEnabled(true);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setItemsExpandable(false);
    setAutoScroll(true);
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DropOnly);
    setDropIndicatorShown(true);
#if defined(Q_OS_MACOS)
    setAttribute(Qt::WA_MacShowFocusRect, false);
    new MacOSShiftClickHandler(this);
#endif
    header()->setFirstSectionMovable(true);
    header()->setStretchLastSection(false);
    // The style shortens the text, with the correct font
    header()->setTextElideMode(Qt::ElideNone);

    // Default hidden columns
    if (!columnLoaded)
    {
        // Few columns, so names can be read. The others are in the display menu.
        const QHash<int, int> defaultWidths
        {
            {TransferListModel::TR_NAME, NAME_MIN_WIDTH},
            {TransferListModel::TR_PROGRESS, 100},
            {TransferListModel::TR_STATUS, 196},
            {TransferListModel::TR_DLSPEED, 100},
            {TransferListModel::TR_UPSPEED, 88},
            {TransferListModel::TR_ETA, 72},
            {TransferListModel::TR_SIZE, 88}
        };
        for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
        {
            setColumnHidden(i, !defaultWidths.contains(i));
            if (defaultWidths.contains(i))
                setColumnWidth(i, defaultWidths[i]);
        }
        for (int i = 0; i < DEFAULT_COLUMNS.size(); ++i)
            header()->moveSection(header()->visualIndex(DEFAULT_COLUMNS[i]), i);
    }

    //Ensure that at least one column is visible at all times
    bool atLeastOne = false;
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
    {
        if (!isColumnHidden(i))
        {
            atLeastOne = true;
            break;
        }
    }
    if (!atLeastOne)
        setColumnHidden(TransferListModel::TR_NAME, false);

    //When adding/removing columns between versions some may
    //end up being size 0 when the new version is launched with
    //a conf file from the previous version.
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
    {
        if ((columnWidth(i) <= 0) && (!isColumnHidden(i)))
            resizeColumnToContents(i);
    }

    setContextMenuPolicy(Qt::CustomContextMenu);

    // Listen for list events
    connect(this, &QAbstractItemView::doubleClicked, this, &TransferListWidget::torrentDoubleClicked);
    connect(this, &QWidget::customContextMenuRequested, this, &TransferListWidget::displayListMenu);
    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header(), &QWidget::customContextMenuRequested, this, &TransferListWidget::displayColumnHeaderMenu);
    connect(header(), &QHeaderView::sectionMoved, this, &TransferListWidget::saveSettings);
    connect(header(), &QHeaderView::sectionResized, this, [this]
    {
        if (m_isFittingColumns)
            return;
        saveSettings();
        // The other columns keep their width while the user drags the border of one
        QMetaObject::invokeMethod(this, &TransferListWidget::fitColumns, Qt::QueuedConnection);
    });
    connect(header(), &QHeaderView::sortIndicatorChanged, this, &TransferListWidget::saveSettings);

    const auto onRowsChanged = [this]
    {
        m_header->updateCheckState();
        emit visibleTorrentsCountChanged();
    };
    connect(m_sortFilterModel, &QAbstractItemModel::rowsInserted, this, onRowsChanged);
    connect(m_sortFilterModel, &QAbstractItemModel::rowsRemoved, this, onRowsChanged);
    connect(m_sortFilterModel, &QAbstractItemModel::modelReset, this, onRowsChanged);
    connect(m_sortFilterModel, &QAbstractItemModel::layoutChanged, this, onRowsChanged);

    const auto *editHotkey = new QShortcut(Qt::Key_F2, this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(editHotkey, &QShortcut::activated, this, &TransferListWidget::renameSelectedTorrent);
    const auto *deleteHotkey = new QShortcut(Utils::KeySequence::deleteItem(), this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, &TransferListWidget::softDeleteSelectedTorrents);
    const auto *permDeleteHotkey = new QShortcut(Utils::KeySequence::permanentlyDeleteItem(), this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, &TransferListWidget::permDeleteSelectedTorrents);
    const auto *doubleClickHotkeyReturn = new QShortcut(Qt::Key_Return, this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(doubleClickHotkeyReturn, &QShortcut::activated, this, &TransferListWidget::torrentDoubleClicked);
    const auto *doubleClickHotkeyEnter = new QShortcut(Qt::Key_Enter, this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(doubleClickHotkeyEnter, &QShortcut::activated, this, &TransferListWidget::torrentDoubleClicked);
    const auto *recheckHotkey = new QShortcut((Qt::CTRL | Qt::Key_R), this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(recheckHotkey, &QShortcut::activated, this, &TransferListWidget::recheckSelectedTorrents);
    const auto *forceStartHotkey = new QShortcut((Qt::CTRL | Qt::Key_M), this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(forceStartHotkey, &QShortcut::activated, this, &TransferListWidget::forceStartSelectedTorrents);
}

TransferListWidget::~TransferListWidget()
{
    finishRemoval();

    // Save settings
    saveSettings();
}

bool TransferListWidget::isCompact() const
{
    return m_delegate->isCompact();
}

void TransferListWidget::setCompact(const bool value)
{
    if (value == isCompact())
        return;

    m_storeCompact = value;
    m_delegate->setCompact(value);
    // The row heights are measured again
    scheduleDelayedItemsLayout();
}

TransferListModel *TransferListWidget::getSourceModel() const
{
    return m_listModel;
}

void TransferListWidget::previewFile(const Path &filePath)
{
    Utils::Gui::openPath(filePath);
}

QModelIndex TransferListWidget::mapToSource(const QModelIndex &index) const
{
    Q_ASSERT(index.isValid());
    if (index.model() == m_sortFilterModel)
        return m_sortFilterModel->mapToSource(index);
    return index;
}

QModelIndexList TransferListWidget::mapToSource(const QModelIndexList &indexes) const
{
    QModelIndexList result;
    result.reserve(indexes.size());
    for (const QModelIndex &index : indexes)
        result.append(mapToSource(index));

    return result;
}

QModelIndex TransferListWidget::mapFromSource(const QModelIndex &index) const
{
    Q_ASSERT(index.isValid());
    Q_ASSERT(index.model() == m_sortFilterModel);
    return m_sortFilterModel->mapFromSource(index);
}

void TransferListWidget::torrentDoubleClicked()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    if ((selectedIndexes.size() != 1) || !selectedIndexes.first().isValid())
        return;

    const QModelIndex index = m_listModel->index(mapToSource(selectedIndexes.first()).row());
    BitTorrent::Torrent *const torrent = m_listModel->torrentHandle(index);
    if (!torrent)
        return;

    int action;
    if (torrent->isFinished())
        action = Preferences::instance()->getActionOnDblClOnTorrentFn();
    else
        action = Preferences::instance()->getActionOnDblClOnTorrentDl();

    switch (action)
    {
    case TOGGLE_STOP:
        if (torrent->isStopped())
            torrent->start();
        else
            torrent->stop();
        break;
    case PREVIEW_FILE:
        if (torrentContainsPreviewableFiles(torrent))
        {
            openPreviewSelectDialog(torrent);
        }
        else
        {
            openDestinationFolder(torrent);
        }
        break;
    case OPEN_DEST:
        openDestinationFolder(torrent);
        break;
    case SHOW_OPTIONS:
        setTorrentOptions();
        break;
    case SHOW_DETAILS:
        emit detailsRequested();
        break;
    }
}

QList<BitTorrent::Torrent *> TransferListWidget::getSelectedTorrents() const
{
    const QModelIndexList selectedRows = selectionModel()->selectedRows();

    QList<BitTorrent::Torrent *> torrents;
    torrents.reserve(selectedRows.size());
    for (const QModelIndex &index : selectedRows)
        torrents << m_listModel->torrentHandle(mapToSource(index));
    return torrents;
}

QList<BitTorrent::Torrent *> TransferListWidget::getVisibleTorrents() const
{
    const int visibleTorrentsCount = m_sortFilterModel->rowCount();

    QList<BitTorrent::Torrent *> torrents;
    torrents.reserve(visibleTorrentsCount);
    for (int i = 0; i < visibleTorrentsCount; ++i)
        torrents << m_listModel->torrentHandle(mapToSource(m_sortFilterModel->index(i, 0)));
    return torrents;
}

void TransferListWidget::setSelectedTorrentsLocation()
{
    if (const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents(); !torrents.isEmpty())
        setTorrentsLocation(torrents);
}

QDialog *TransferListWidget::setTorrentsLocation(const QList<BitTorrent::Torrent *> &torrents)
{
    Q_ASSERT(!torrents.isEmpty());

    // The selection can change while the dialog is open
    QList<BitTorrent::TorrentID> torrentIDs;
    torrentIDs.reserve(torrents.size());
    for (const BitTorrent::Torrent *torrent : torrents)
        torrentIDs.append(torrent->id());

    auto *dialog = new SetLocationDialog(torrents.first()->savePath()
            , ((torrents.size() == 1) ? torrents.first()->name() : tr("%1 torrents").arg(torrents.size())), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [dialog, torrentIDs]
    {
        const Path newLocation = dialog->location();
        for (const BitTorrent::TorrentID &id : torrentIDs)
        {
            if (BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
            {
                // Actually move storage
                torrent->setAutoTMMEnabled(false);
                torrent->setSavePath(newLocation);
            }
        }
    });
    dialog->open();
    return dialog;
}

void TransferListWidget::pauseSession()
{
    BitTorrent::Session::instance()->pause();
}

void TransferListWidget::resumeSession()
{
    BitTorrent::Session::instance()->resume();
}

void TransferListWidget::startSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->start();
}

void TransferListWidget::forceStartSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->start(BitTorrent::TorrentOperatingMode::Forced);
}

void TransferListWidget::startVisibleTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getVisibleTorrents()))
        torrent->start();
}

void TransferListWidget::forceStartVisibleTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getVisibleTorrents()))
        torrent->start(BitTorrent::TorrentOperatingMode::Forced);
}

void TransferListWidget::stopSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->stop();
}

void TransferListWidget::stopVisibleTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getVisibleTorrents()))
        torrent->stop();
}

void TransferListWidget::softDeleteSelectedTorrents()
{
    // Nothing is lost when the files stay, so there is no question. The user can take it back.
    deleteSelectedTorrents(Preferences::instance()->removeTorrentContent());
}

void TransferListWidget::permDeleteSelectedTorrents()
{
    deleteSelectedTorrents(true);
}

void TransferListWidget::deleteSelectedTorrents(const bool deleteLocalFiles)
{
    if (app()->mainWindow()->currentTabWidget() != this) return;

    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    if (torrents.empty()) return;

    if (!deleteLocalFiles)
        removeTorrents(toTorrentIDs(torrents), false);
    else if (Preferences::instance()->confirmTorrentDeletion())
        confirmRemoval(torrents, true);
    else
        removeTorrents(toTorrentIDs(torrents), true);
}

void TransferListWidget::deleteVisibleTorrents()
{
    const QList<BitTorrent::Torrent *> torrents = getVisibleTorrents();
    if (torrents.empty()) return;

    if (Preferences::instance()->confirmTorrentDeletion())
        confirmRemoval(torrents, false);
    else
        removeTorrents(toTorrentIDs(torrents), false);
}

void TransferListWidget::confirmRemoval(const QList<BitTorrent::Torrent *> &torrents, const bool deleteLocalFiles)
{
    // Only the torrents that the dialog has counted are removed, even if the list changes in the meantime
    const QList<BitTorrent::TorrentID> torrentIDs = toTorrentIDs(torrents);
    auto *dialog = new DeletionConfirmationDialog(this, torrents, deleteLocalFiles);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &DeletionConfirmationDialog::accepted, this, [this, dialog, torrentIDs]
    {
        removeTorrents(torrentIDs, dialog->isRemoveContentSelected());
    });
    dialog->open();
}

void TransferListWidget::removeTorrents(const QList<BitTorrent::TorrentID> &torrentIDs, const bool deleteLocalFiles)
{
    finishRemoval();

    auto *session = BitTorrent::Session::instance();
    if (deleteLocalFiles)
    {
        for (const BitTorrent::TorrentID &id : torrentIDs)
            session->removeTorrent(id, BitTorrent::TorrentRemoveOption::RemoveContent);
        return;
    }

    const BitTorrent::Torrent *firstTorrent = session->getTorrent(torrentIDs.first());
    if (!firstTorrent)
        return;

    // The torrents leave the list now. They are removed when the message with the Undo button is gone.
    const QString text = (torrentIDs.size() == 1)
            ? tr("Removed “%1”.", "Removed “ubuntu-linux-iso”.").arg(firstTorrent->name())
            : tr("Removed %1 torrents.").arg(torrentIDs.size());
    m_removedTorrents = torrentIDs;
    m_sortFilterModel->setHiddenTorrents({torrentIDs.cbegin(), torrentIDs.cend()});

    m_removalToast = Toast::show(window(), Toast::Type::Plain, text, tr("Undo"));
    connect(m_removalToast, &Toast::actionTriggered, this, [this]
    {
        m_removedTorrents.clear();
        m_sortFilterModel->setHiddenTorrents({});
    });
    connect(m_removalToast, &Toast::expired, this, &TransferListWidget::finishRemoval);
}

void TransferListWidget::finishRemoval()
{
    if (m_removedTorrents.isEmpty())
        return;

    const QList<BitTorrent::TorrentID> torrentIDs = std::exchange(m_removedTorrents, {});
    if (m_removalToast)
    {
        m_removalToast->disconnect(this);
        m_removalToast->close();
    }
    for (const BitTorrent::TorrentID &id : torrentIDs)
        BitTorrent::Session::instance()->removeTorrent(id, BitTorrent::TorrentRemoveOption::KeepContent);
    m_sortFilterModel->setHiddenTorrents({});
}

void TransferListWidget::increaseQueuePosSelectedTorrents()
{
    qDebug() << Q_FUNC_INFO;
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->increaseTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::decreaseQueuePosSelectedTorrents()
{
    qDebug() << Q_FUNC_INFO;
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->decreaseTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::topQueuePosSelectedTorrents()
{
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->topTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::bottomQueuePosSelectedTorrents()
{
    if (app()->mainWindow()->currentTabWidget() == this)
        BitTorrent::Session::instance()->bottomTorrentsQueuePos(extractIDs(getSelectedTorrents()));
}

void TransferListWidget::copySelectedMagnetURIs() const
{
    QStringList magnetUris;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        magnetUris << torrent->createMagnetURI();

    qApp->clipboard()->setText(magnetUris.join(u'\n'));
}

void TransferListWidget::copySelectedNames() const
{
    QStringList torrentNames;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrentNames << torrent->name();

    qApp->clipboard()->setText(torrentNames.join(u'\n'));
}

void TransferListWidget::copyContentPaths() const
{
    QStringList contentPaths;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        const Path contentPath = torrent->contentPath();
        if (!contentPath.isEmpty())
            contentPaths << contentPath.toString();
    }

    qApp->clipboard()->setText(contentPaths.join(u'\n'));
}

void TransferListWidget::copySelectedInfohashes(const CopyInfohashPolicy policy) const
{
    const auto selectedTorrents = getSelectedTorrents();
    QStringList infoHashes;
    infoHashes.reserve(selectedTorrents.size());
    switch (policy)
    {
    case CopyInfohashPolicy::Version1:
        for (const BitTorrent::Torrent *torrent : selectedTorrents)
        {
            if (const auto infoHash = torrent->infoHash().v1(); infoHash.isValid())
                infoHashes << infoHash.toString();
        }
        break;
    case CopyInfohashPolicy::Version2:
        for (const BitTorrent::Torrent *torrent : selectedTorrents)
        {
            if (const auto infoHash = torrent->infoHash().v2(); infoHash.isValid())
                infoHashes << infoHash.toString();
        }
        break;
    }

    qApp->clipboard()->setText(infoHashes.join(u'\n'));
}

void TransferListWidget::copySelectedIDs() const
{
    QStringList torrentIDs;
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrentIDs << torrent->id().toString();

    qApp->clipboard()->setText(torrentIDs.join(u'\n'));
}

void TransferListWidget::copySelectedComments() const
{
    QStringList torrentComments;
    for (const BitTorrent::Torrent *torrent : asConst(getSelectedTorrents()))
    {
        if (!torrent->comment().isEmpty())
            torrentComments << torrent->comment();
    }

    qApp->clipboard()->setText(torrentComments.join(u"\n---------\n"));
}

void TransferListWidget::hideQueuePosColumn(bool hide)
{
    // The user shows this column in the display menu
    if (!hide)
        return;

    setColumnHidden(TransferListModel::TR_QUEUE_POSITION, hide);
}

void TransferListWidget::openSelectedTorrentsFolder()
{
    QSet<Path> paths;
#ifdef Q_OS_MACOS
    // On macOS you expect both the files and folders to be opened in their parent
    // folders prehilighted for opening, so we use a custom method.
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        const Path contentPath = torrent->contentPath();
        paths.insert(!contentPath.isEmpty() ? contentPath : torrent->savePath());
    }
    MacUtils::openFiles(PathList(paths.cbegin(), paths.cend()));
#else
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        const Path contentPath = torrent->contentPath();
        const Path openedPath = (!contentPath.isEmpty() ? contentPath : torrent->savePath());
        if (!paths.contains(openedPath))
        {
            if (torrent->filesCount() == 1)
                Utils::Gui::openFolderSelect(openedPath);
            else
                Utils::Gui::openPath(openedPath);
        }
        paths.insert(openedPath);
    }
#endif // Q_OS_MACOS
}

void TransferListWidget::openDestinationFolder(const BitTorrent::Torrent *const torrent)
{
    const Path contentPath = torrent->contentPath();
    const Path openedPath = (!contentPath.isEmpty() ? contentPath : torrent->savePath());
#ifdef Q_OS_MACOS
    MacUtils::openFiles({openedPath});
#else
    if (torrent->filesCount() == 1)
        Utils::Gui::openFolderSelect(openedPath);
    else
        Utils::Gui::openPath(openedPath);
#endif
}

void TransferListWidget::previewSelectedTorrents()
{
    for (const BitTorrent::Torrent *torrent : asConst(getSelectedTorrents()))
    {
        if (torrentContainsPreviewableFiles(torrent))
        {
            openPreviewSelectDialog(torrent);
        }
        else
        {
            QMessageBox::critical(this, tr("Unable to preview"), tr("The selected torrent \"%1\" does not contain previewable files")
                .arg(torrent->name()));
        }
    }
}

void TransferListWidget::setTorrentOptions()
{
    const QList<BitTorrent::Torrent *> selectedTorrents = getSelectedTorrents();
    if (selectedTorrents.empty()) return;

    auto *dialog = new TorrentOptionsDialog {this, selectedTorrents};
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void TransferListWidget::recheckSelectedTorrents()
{
    if (Preferences::instance()->confirmTorrentRecheck())
    {
        QMessageBox::StandardButton ret = QMessageBox::question(this, tr("Recheck confirmation"), tr("Are you sure you want to recheck the selected torrent(s)?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (ret != QMessageBox::Yes) return;
    }

    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->forceRecheck();
}

void TransferListWidget::reannounceSelectedTorrents()
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        torrent->forceReannounce();
        torrent->forceDHTAnnounce();
    }
}

int TransferListWidget::visibleColumnsCount() const
{
    int count = 0;
    for (int i = 0, iMax = header()->count(); i < iMax; ++i)
    {
        if (!isColumnHidden(i))
            ++count;
    }

    return count;
}

// hide/show columns menu
void TransferListWidget::displayColumnHeaderMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setTitle(tr("Column visibility"));

    QList<int> columns;
    columns.reserve(TransferListModel::NB_COLUMNS);
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
        columns.append(i);
    fillColumnsMenu(menu, columns);

    menu->addSeparator();
    QAction *resizeAction = menu->addAction(tr("Resize columns"), this, &TransferListWidget::resizeColumnsToContents);
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}

void TransferListWidget::fillColumnsMenu(QMenu *menu, const QList<int> &columns)
{
    menu->setToolTipsVisible(true);

    for (const int column : columns)
    {
        if (!BitTorrent::Session::instance()->isQueueingSystemEnabled() && (column == TransferListModel::TR_QUEUE_POSITION))
            continue;

        const auto columnName = m_listModel->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
        const QVariant columnToolTip = m_listModel->headerData(column, Qt::Horizontal, Qt::ToolTipRole);
        QAction *action = menu->addAction(columnName, this, [this, column](const bool checked)
        {
            if (!checked && (visibleColumnsCount() <= 1))
                return;

            setColumnShown(column, checked);
        });
        action->setCheckable(true);
        action->setChecked(isColumnShown(column));
        if (!columnToolTip.isNull())
            action->setToolTip(columnToolTip.toString());
    }
}

void TransferListWidget::resizeColumnsToContents()
{
    for (int i = 0, count = header()->count(); i < count; ++i)
    {
        if (!isColumnHidden(i))
            resizeColumnToContents(i);
    }
    saveSettings();
    fitColumns();
}

bool TransferListWidget::isColumnShown(const int column) const
{
    return !isColumnHidden(column) || m_columnsWithoutRoom.contains(column);
}

void TransferListWidget::setColumnShown(const int column, const bool shown)
{
    m_columnsWithoutRoom.remove(column);
    setColumnHidden(column, !shown);
    if (shown && (columnWidth(column) <= 5))
        resizeColumnToContents(column);

    saveSettings();
    fitColumns();
}

void TransferListWidget::fitColumns()
{
    if (m_isFittingColumns)
        return;

    QList<int> shownColumns;
    for (int i = 0; i < TransferListModel::NB_COLUMNS; ++i)
    {
        if (isColumnShown(i))
            shownColumns.append(i);
    }

    m_isFittingColumns = true;

    // With other columns the user arranges the widths and can scroll sideways
    const bool canFit = shownColumns.contains(TransferListModel::TR_NAME)
            && std::ranges::all_of(shownColumns, [](const int column) { return DEFAULT_COLUMNS.contains(column); });

    int neededWidth = NAME_MIN_WIDTH;
    QSet<int> columnsWithoutRoom;
    if (canFit)
    {
        // A hidden section has no size, so it must be visible to be measured
        for (const int column : asConst(m_columnsWithoutRoom))
            setColumnHidden(column, false);
        for (const int column : asConst(shownColumns))
            neededWidth += (column == TransferListModel::TR_NAME) ? 0 : columnWidth(column);

        for (const int column : {TransferListModel::TR_SIZE, TransferListModel::TR_UPSPEED, TransferListModel::TR_ETA, TransferListModel::TR_DLSPEED})
        {
            if (neededWidth <= viewport()->width())
                break;
            if (!shownColumns.contains(column))
                continue;
            neededWidth -= columnWidth(column);
            columnsWithoutRoom.insert(column);
        }
    }

    for (const int column : asConst(shownColumns))
        setColumnHidden(column, columnsWithoutRoom.contains(column));
    m_columnsWithoutRoom = columnsWithoutRoom;

    if (canFit)
        setColumnWidth(TransferListModel::TR_NAME, (NAME_MIN_WIDTH + qMax(0, (viewport()->width() - neededWidth))));

    m_isFittingColumns = false;
}

void TransferListWidget::setSelectedTorrentsSuperSeeding(const bool enabled) const
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
    {
        if (torrent->hasMetadata())
            torrent->setSuperSeeding(enabled);
    }
}

void TransferListWidget::setSelectedTorrentsSequentialDownload(const bool enabled) const
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->setSequentialDownload(enabled);
}

void TransferListWidget::setSelectedFirstLastPiecePrio(const bool enabled) const
{
    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->setFirstLastPiecePriority(enabled);
}

void TransferListWidget::setSelectedAutoTMMEnabled(const bool enabled)
{
    if (enabled)
    {
        const QMessageBox::StandardButton btn = QMessageBox::question(this, tr("Enable automatic torrent management")
                , tr("Are you sure you want to enable Automatic Torrent Management for the selected torrent(s)? They may be relocated.")
                , (QMessageBox::Yes | QMessageBox::No), QMessageBox::Yes);
        if (btn != QMessageBox::Yes) return;
    }

    for (BitTorrent::Torrent *const torrent : asConst(getSelectedTorrents()))
        torrent->setAutoTMMEnabled(enabled);
}

void TransferListWidget::askNewCategoryForSelection()
{
    const QString newCategoryName = TorrentCategoryDialog::createCategory(this);
    if (!newCategoryName.isEmpty())
        setSelectionCategory(newCategoryName);
}

void TransferListWidget::askAddTagsForSelection()
{
    const TagSet tags = askTagsForSelection(tr("Add tags"));
    for (const Tag &tag : tags)
        addSelectionTag(tag);
}

void TransferListWidget::editTorrentTrackers()
{
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    QList<BitTorrent::TrackerEntry> commonTrackers;

    if (!torrents.empty())
    {
        for (const BitTorrent::TrackerEntryStatus &status : asConst(torrents[0]->trackers()))
            commonTrackers.append({.url = status.url, .tier = status.tier});

        for (const BitTorrent::Torrent *torrent : torrents)
        {
            QSet<BitTorrent::TrackerEntry> trackerSet;
            for (const BitTorrent::TrackerEntryStatus &status : asConst(torrent->trackers()))
                trackerSet.insert({.url = status.url, .tier = status.tier});

            commonTrackers.removeIf([&trackerSet](const BitTorrent::TrackerEntry &entry)
            {
                return !trackerSet.contains(entry);
            });
        }
    }

    auto *trackerDialog = new TrackerEntriesDialog(this);
    trackerDialog->setAttribute(Qt::WA_DeleteOnClose);
    trackerDialog->setTrackers(commonTrackers);

    connect(trackerDialog, &QDialog::accepted, this, [torrents, trackerDialog]()
    {
        for (BitTorrent::Torrent *torrent : torrents)
            torrent->replaceTrackers(trackerDialog->trackers());
    });

    trackerDialog->open();
}

void TransferListWidget::manageTorrentContent()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    if ((selectedIndexes.size() != 1) || !selectedIndexes.first().isValid())
        return;

    const QModelIndex modelIndex = m_listModel->index(mapToSource(selectedIndexes.first()).row(), TransferListModel::TR_NAME);
    BitTorrent::Torrent *const torrent = m_listModel->torrentHandle(modelIndex);
    if (!torrent)
        return;

    auto *dialog = new TorrentContentLayoutDialog(torrent, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(torrent, &QObject::destroyed, dialog, &QDialog::reject);
    dialog->open();
}

void TransferListWidget::exportTorrent()
{
    if (getSelectedTorrents().isEmpty())
        return;

    auto *fileDialog = new QFileDialog(this, tr("Choose folder to save exported .torrent files"));
    fileDialog->setAttribute(Qt::WA_DeleteOnClose);
    fileDialog->setFileMode(QFileDialog::Directory);
    fileDialog->setOptions(QFileDialog::ShowDirsOnly);
    connect(fileDialog, &QFileDialog::fileSelected, this, [this](const QString &dir)
    {
        const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
        if (torrents.isEmpty())
            return;

        const Path savePath {dir};
        if (!savePath.exists())
            return;

        const QString errorMsg = tr("Export .torrent file failed. Torrent: \"%1\". Save path: \"%2\". Reason: \"%3\"");

        bool hasError = false;
        for (const BitTorrent::Torrent *torrent : torrents)
        {
            const QString validName = Utils::Fs::toValidFileName(torrent->name());
            QString torrentExportFilename = u"%1.torrent"_s.arg(validName);
            Path newTorrentPath = savePath / Path(torrentExportFilename);
            int counter = 0;
            while (newTorrentPath.exists())
            {
                // Append number to torrent name to make it unique
                torrentExportFilename = u"%1 (%2).torrent"_s.arg(validName).arg(++counter);
                newTorrentPath = savePath / Path(torrentExportFilename);
            }

            if (const nonstd::expected<void, QString> result = torrent->exportToFile(newTorrentPath); !result)
            {
                LogMsg(errorMsg.arg(torrent->name(), newTorrentPath.toString(), result.error()) , Log::WARNING);
                hasError = true;
            }
        }

        if (hasError)
        {
            QMessageBox::warning(this, tr("Export .torrent file error")
                , tr("Errors occurred when exporting .torrent files. Check execution log for details."));
        }
    });

    fileDialog->open();
}

void TransferListWidget::confirmRemoveAllTagsForSelection()
{
    QMessageBox::StandardButton response = QMessageBox::question(
        this, tr("Remove All Tags"), tr("Remove all tags from selected torrents?"),
        QMessageBox::Yes | QMessageBox::No);
    if (response == QMessageBox::Yes)
        clearSelectionTags();
}

TagSet TransferListWidget::askTagsForSelection(const QString &dialogTitle)
{
    const std::optional<QString> tagsInput = AutoExpandableDialog::getValidText(this, dialogTitle, tr("Comma-separated tags:"), {}
            , [](const QString &text) -> QString
    {
        for (const QString &tagStr : asConst(text.split(u',', Qt::SkipEmptyParts)))
        {
            if (const Tag tag {tagStr}; !tag.isValid())
                return tr("Tag name: '%1' is invalid").arg(tag.toString());
        }
        return {};
    });

    TagSet tags;
    for (const QString &tagStr : asConst(tagsInput.value_or(QString()).trimmed().split(u',', Qt::SkipEmptyParts)))
        tags.insert(Tag(tagStr));
    return tags;
}

void TransferListWidget::applyToSelectedTorrents(const std::function<void (BitTorrent::Torrent *const)> &fn)
{
    // Changing the data may affect the layout of the sort/filter model, which in turn may invalidate
    // the indexes previously obtained from selection model before we process them all.
    // Therefore, we must map all the selected indexes to source before start processing them.
    const QModelIndexList sourceRows = mapToSource(selectionModel()->selectedRows());
    for (const QModelIndex &index : sourceRows)
    {
        BitTorrent::Torrent *const torrent = m_listModel->torrentHandle(index);
        Q_ASSERT(torrent);
        fn(torrent);
    }
}

void TransferListWidget::renameSelectedTorrent()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    if ((selectedIndexes.size() != 1) || !selectedIndexes.first().isValid())
        return;

    const QModelIndex mi = m_listModel->index(mapToSource(selectedIndexes.first()).row(), TransferListModel::TR_NAME);
    BitTorrent::Torrent *const torrent = m_listModel->torrentHandle(mi);
    if (!torrent)
        return;

    // Ask for a new Name
    bool ok = false;
    QString name = AutoExpandableDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, torrent->name(), &ok);
    if (ok && !name.isEmpty())
    {
        name.replace(QRegularExpression(u"\r?\n|\r"_s), u" "_s);
        // Rename the torrent
        m_listModel->setData(mi, name, Qt::DisplayRole);
    }
}

void TransferListWidget::setSelectionCategory(const QString &category)
{
    applyToSelectedTorrents([&category](BitTorrent::Torrent *torrent) { torrent->setCategory(category); });
}

void TransferListWidget::addSelectionTag(const Tag &tag)
{
    applyToSelectedTorrents([&tag](BitTorrent::Torrent *const torrent) { torrent->addTag(tag); });
}

void TransferListWidget::removeSelectionTag(const Tag &tag)
{
    applyToSelectedTorrents([&tag](BitTorrent::Torrent *const torrent) { torrent->removeTag(tag); });
}

void TransferListWidget::clearSelectionTags()
{
    applyToSelectedTorrents([](BitTorrent::Torrent *const torrent) { torrent->clearTags(); });
}

void TransferListWidget::displayListMenu()
{
    popupListMenu(QCursor::pos());
}

void TransferListWidget::fillCategoryMenu(QMenu *menu)
{
    const QList<BitTorrent::Torrent *> torrents = getSelectedTorrents();
    const QString firstCategory = torrents.isEmpty() ? QString() : torrents.first()->category();
    const bool allSameCategory = !torrents.isEmpty() && std::ranges::all_of(torrents
            , [&firstCategory](const BitTorrent::Torrent *torrent) { return torrent->category() == firstCategory; });

    QStringList categories = BitTorrent::Session::instance()->categories();
    std::ranges::sort(categories, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("&New...", "New category...")
        , this, &TransferListWidget::askNewCategoryForSelection);
    menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s), tr("&Reset", "Reset category")
        , this, [this]() { setSelectionCategory(u""_s); });
    menu->addSeparator();

    for (const QString &category : asConst(categories))
    {
        const QString escapedCategory = QString(category).replace(u'&', u"&&"_s);  // avoid '&' becomes accelerator key
        QAction *categoryAction = menu->addAction(UIThemeManager::instance()->getIcon(u"view-categories"_s), escapedCategory
            , this, [this, category]() { setSelectionCategory(category); });

        if (allSameCategory && (category == firstCategory))
        {
            categoryAction->setCheckable(true);
            categoryAction->setChecked(true);
        }
    }
}

void TransferListWidget::fillTagsMenu(QMenu *menu)
{
    TagSet tagsInAny;
    TagSet tagsInAll;
    bool first = true;
    for (const BitTorrent::Torrent *torrent : asConst(getSelectedTorrents()))
    {
        const TagSet torrentTags = torrent->tags();
        tagsInAny.unite(torrentTags);
        if (first)
            tagsInAll = torrentTags;
        else
            tagsInAll.intersect(torrentTags);
        first = false;
    }

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("&Add...", "Add / assign multiple tags...")
        , this, &TransferListWidget::askAddTagsForSelection);
    menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s), tr("&Remove All", "Remove all tags")
        , this, [this]()
    {
        if (Preferences::instance()->confirmRemoveAllTags())
            confirmRemoveAllTagsForSelection();
        else
            clearSelectionTags();
    });
    menu->addSeparator();

    const TagSet tags = BitTorrent::Session::instance()->tags();
    for (const Tag &tag : asConst(tags))
    {
        auto *action = new TriStateAction(Utils::Gui::tagToWidgetText(tag), menu);
        action->setCloseOnInteraction(false);

        const Qt::CheckState initialState = tagsInAll.contains(tag) ? Qt::Checked
                                            : tagsInAny.contains(tag) ? Qt::PartiallyChecked : Qt::Unchecked;
        action->setCheckState(initialState);

        connect(action, &QAction::toggled, this, [this, tag](const bool checked)
        {
            if (checked)
                addSelectionTag(tag);
            else
                removeSelectionTag(tag);
        });

        menu->addAction(action);
    }
}

void TransferListWidget::popupListMenu(const QPoint &position)
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    if (selectedIndexes.isEmpty())
        return;

    auto *listMenu = new QMenu(this);
    listMenu->setAttribute(Qt::WA_DeleteOnClose);
    listMenu->setToolTipsVisible(true);

    // Create actions

    auto *actionStart = new QAction(UIThemeManager::instance()->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("&Start", "Resume/start the torrent"), listMenu);
    connect(actionStart, &QAction::triggered, this, &TransferListWidget::startSelectedTorrents);
    auto *actionStop = new QAction(UIThemeManager::instance()->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Sto&p", "Stop the torrent"), listMenu);
    connect(actionStop, &QAction::triggered, this, &TransferListWidget::stopSelectedTorrents);
    auto *actionForceStart = new QAction(UIThemeManager::instance()->getIcon(u"torrent-start-forced"_s, u"media-playback-start"_s), tr("Force Star&t", "Force Resume/start the torrent"), listMenu);
    connect(actionForceStart, &QAction::triggered, this, &TransferListWidget::forceStartSelectedTorrents);
    auto *actionDelete = new QAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("&Remove", "Remove the torrent"), listMenu);
    connect(actionDelete, &QAction::triggered, this, &TransferListWidget::softDeleteSelectedTorrents);
    auto *actionDeleteContent = new QAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("Remove with files...", "Remove the torrent and its files"), listMenu);
    connect(actionDeleteContent, &QAction::triggered, this, &TransferListWidget::permDeleteSelectedTorrents);
    auto *actionPreviewFile = new QAction(UIThemeManager::instance()->getIcon(u"view-preview"_s), tr("Pre&view file..."), listMenu);
    connect(actionPreviewFile, &QAction::triggered, this, &TransferListWidget::previewSelectedTorrents);
    auto *actionTorrentOptions = new QAction(UIThemeManager::instance()->getIcon(u"torrent-options"_s, u"configure"_s), tr("Torrent &options..."), listMenu);
    connect(actionTorrentOptions, &QAction::triggered, this, &TransferListWidget::setTorrentOptions);
    auto *actionOpenDestinationFolder = new QAction(UIThemeManager::instance()->getIcon(u"directory"_s), tr("Open destination &folder"), listMenu);
    connect(actionOpenDestinationFolder, &QAction::triggered, this, &TransferListWidget::openSelectedTorrentsFolder);
    auto *actionIncreaseQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-up"_s), tr("Move &up", "i.e. move up in the queue"), listMenu);
    connect(actionIncreaseQueuePos, &QAction::triggered, this, &TransferListWidget::increaseQueuePosSelectedTorrents);
    auto *actionDecreaseQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-down"_s), tr("Move &down", "i.e. Move down in the queue"), listMenu);
    connect(actionDecreaseQueuePos, &QAction::triggered, this, &TransferListWidget::decreaseQueuePosSelectedTorrents);
    auto *actionTopQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-top"_s), tr("Move to &top", "i.e. Move to top of the queue"), listMenu);
    connect(actionTopQueuePos, &QAction::triggered, this, &TransferListWidget::topQueuePosSelectedTorrents);
    auto *actionBottomQueuePos = new QAction(UIThemeManager::instance()->getIcon(u"go-bottom"_s), tr("Move to &bottom", "i.e. Move to bottom of the queue"), listMenu);
    connect(actionBottomQueuePos, &QAction::triggered, this, &TransferListWidget::bottomQueuePosSelectedTorrents);
    auto *actionSetTorrentPath = new QAction(UIThemeManager::instance()->getIcon(u"set-location"_s, u"inode-directory"_s), tr("Set loc&ation..."), listMenu);
    connect(actionSetTorrentPath, &QAction::triggered, this, &TransferListWidget::setSelectedTorrentsLocation);
    auto *actionForceRecheck = new QAction(UIThemeManager::instance()->getIcon(u"force-recheck"_s, u"document-edit-verify"_s), tr("Force rec&heck"), listMenu);
    connect(actionForceRecheck, &QAction::triggered, this, &TransferListWidget::recheckSelectedTorrents);
    auto *actionForceReannounce = new QAction(UIThemeManager::instance()->getIcon(u"reannounce"_s, u"document-edit-verify"_s), tr("Force r&eannounce"), listMenu);
    connect(actionForceReannounce, &QAction::triggered, this, &TransferListWidget::reannounceSelectedTorrents);
    auto *actionCopyMagnetLink = new QAction(UIThemeManager::instance()->getIcon(u"torrent-magnet"_s, u"kt-magnet"_s), tr("&Magnet link"), listMenu);
    connect(actionCopyMagnetLink, &QAction::triggered, this, &TransferListWidget::copySelectedMagnetURIs);
    auto *actionCopyID = new QAction(UIThemeManager::instance()->getIcon(u"help-about"_s, u"edit-copy"_s), tr("Torrent &ID"), listMenu);
    connect(actionCopyID, &QAction::triggered, this, &TransferListWidget::copySelectedIDs);
    auto *actionCopyComment = new QAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("&Comment"), listMenu);
    connect(actionCopyComment, &QAction::triggered, this, &TransferListWidget::copySelectedComments);
    auto *actionCopyName = new QAction(UIThemeManager::instance()->getIcon(u"name"_s, u"edit-copy"_s), tr("&Name"), listMenu);
    connect(actionCopyName, &QAction::triggered, this, &TransferListWidget::copySelectedNames);
    auto *actionCopyHash1 = new QAction(UIThemeManager::instance()->getIcon(u"hash"_s, u"edit-copy"_s), tr("Info &hash v1"), listMenu);
    connect(actionCopyHash1, &QAction::triggered, this, [this]() { copySelectedInfohashes(CopyInfohashPolicy::Version1); });
    auto *actionCopyHash2 = new QAction(UIThemeManager::instance()->getIcon(u"hash"_s, u"edit-copy"_s), tr("Info h&ash v2"), listMenu);
    connect(actionCopyHash2, &QAction::triggered, this, [this]() { copySelectedInfohashes(CopyInfohashPolicy::Version2); });
    auto *actionCopyContentPath = new QAction(UIThemeManager::instance()->getIcon(u"directory"_s, u"edit-copy"_s), tr("Content &Path"), listMenu);
    connect(actionCopyContentPath, &QAction::triggered, this, &TransferListWidget::copyContentPaths);
    auto *actionSuperSeedingMode = new TriStateAction(tr("Super seeding mode"), listMenu);
    connect(actionSuperSeedingMode, &QAction::triggered, this, &TransferListWidget::setSelectedTorrentsSuperSeeding);
    auto *actionRename = new QAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Re&name..."), listMenu);
    connect(actionRename, &QAction::triggered, this, &TransferListWidget::renameSelectedTorrent);
    auto *actionManageContent = new QAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Manage content..."), listMenu);
    connect(actionManageContent, &QAction::triggered, this, &TransferListWidget::manageTorrentContent);
    auto *actionSequentialDownload = new TriStateAction(tr("Download in sequential order"), listMenu);
    connect(actionSequentialDownload, &QAction::triggered, this, &TransferListWidget::setSelectedTorrentsSequentialDownload);
    auto *actionFirstLastPiecePrio = new TriStateAction(tr("Download first and last pieces first"), listMenu);
    connect(actionFirstLastPiecePrio, &QAction::triggered, this, &TransferListWidget::setSelectedFirstLastPiecePrio);
    auto *actionAutoTMM = new TriStateAction(tr("Automatic Torrent Management"), listMenu);
    actionAutoTMM->setToolTip(tr("Automatic mode means that various torrent properties (e.g. save path) will be decided by the associated category"));
    connect(actionAutoTMM, &QAction::triggered, this, &TransferListWidget::setSelectedAutoTMMEnabled);
    auto *actionEditTracker = new QAction(UIThemeManager::instance()->getIcon(u"trackers"_s, u"edit-rename"_s), tr("Edit trac&kers..."), listMenu);
    connect(actionEditTracker, &QAction::triggered, this, &TransferListWidget::editTorrentTrackers);
    auto *actionExportTorrent = new QAction(UIThemeManager::instance()->getIcon(u"torrent-export"_s, u"edit-copy"_s), tr("E&xport .torrent..."), listMenu);
    connect(actionExportTorrent, &QAction::triggered, this, &TransferListWidget::exportTorrent);
    // End of actions

    // Enable/disable stop/start action given the DL state
    bool needsStop = false, needsStart = false, needsForce = false, needsPreview = false;
    bool allSameSuperSeeding = true;
    bool superSeedingMode = false;
    bool allSameSequentialDownloadMode = true, allSamePrioFirstlast = true;
    bool sequentialDownloadMode = false, prioritizeFirstLast = false;
    bool oneHasMetadata = false, oneNotFinished = false;
    bool allSameAutoTMM = true;
    bool firstAutoTMM = false;
    bool first = true;
    bool hasInfohashV1 = false, hasInfohashV2 = false;
    bool oneCanForceReannounce = false;

    for (const QModelIndex &index : selectedIndexes)
    {
        const BitTorrent::Torrent *torrent = m_listModel->torrentHandle(mapToSource(index));
        if (!torrent)
            continue;

        if (first)
        {
            firstAutoTMM = torrent->isAutoTMMEnabled();
        }

        if (firstAutoTMM != torrent->isAutoTMMEnabled())
             allSameAutoTMM = false;

        if (torrent->hasMetadata())
            oneHasMetadata = true;
        if (!torrent->isFinished())
        {
            oneNotFinished = true;
            if (first)
            {
                sequentialDownloadMode = torrent->isSequentialDownload();
                prioritizeFirstLast = torrent->hasFirstLastPiecePriority();
            }
            else
            {
                if (sequentialDownloadMode != torrent->isSequentialDownload())
                    allSameSequentialDownloadMode = false;
                if (prioritizeFirstLast != torrent->hasFirstLastPiecePriority())
                    allSamePrioFirstlast = false;
            }
        }
        else
        {
            if (!oneNotFinished && allSameSuperSeeding && torrent->hasMetadata())
            {
                if (first)
                    superSeedingMode = torrent->superSeeding();
                else if (superSeedingMode != torrent->superSeeding())
                    allSameSuperSeeding = false;
            }
        }

        if (!torrent->isForced())
            needsForce = true;
        else
            needsStart = true;

        const bool isStopped = torrent->isStopped();
        if (isStopped)
            needsStart = true;
        else
            needsStop = true;

        if (torrent->isErrored() || torrent->hasMissingFiles())
        {
            // If torrent is in "errored" or "missing files" state
            // it cannot keep further processing until you restart it.
            needsStart = true;
            needsForce = true;
        }

        if (torrent->hasMetadata())
            needsPreview = true;

        if (!hasInfohashV1 && torrent->infoHash().v1().isValid())
            hasInfohashV1 = true;
        if (!hasInfohashV2 && torrent->infoHash().v2().isValid())
            hasInfohashV2 = true;

        first = false;

        const bool rechecking = torrent->isChecking();
        if (rechecking)
        {
            needsStart = true;
            needsStop = true;
        }

        const bool queued = torrent->isQueued();
        if (!isStopped && !rechecking && !queued)
            oneCanForceReannounce = true;

        if (oneHasMetadata && oneNotFinished && !allSameSequentialDownloadMode
            && !allSamePrioFirstlast && !allSameSuperSeeding
            && needsStart && needsForce && needsStop && needsPreview && !allSameAutoTMM
            && hasInfohashV1 && hasInfohashV2 && oneCanForceReannounce)
        {
            break;
        }
    }

    // Things that are done often come first. Removing a torrent is the last entry, away from the others.
    if (needsStart)
        listMenu->addAction(actionStart);
    if (needsStop)
        listMenu->addAction(actionStop);
    if (needsForce)
        listMenu->addAction(actionForceStart);
    listMenu->addSeparator();

    listMenu->addAction(actionOpenDestinationFolder);
    if (needsPreview)
        listMenu->addAction(actionPreviewFile);
    if (oneNotFinished)
    {
        actionSequentialDownload->setCheckState(allSameSequentialDownloadMode
            ? (sequentialDownloadMode ? Qt::Checked : Qt::Unchecked)
            : Qt::PartiallyChecked);
        listMenu->addAction(actionSequentialDownload);

        actionFirstLastPiecePrio->setCheckState(allSamePrioFirstlast
            ? (prioritizeFirstLast ? Qt::Checked : Qt::Unchecked)
            : Qt::PartiallyChecked);
        listMenu->addAction(actionFirstLastPiecePrio);
    }
    listMenu->addSeparator();

    QMenu *categoryMenu = listMenu->addMenu(UIThemeManager::instance()->getIcon(u"view-categories"_s), tr("Categor&y"));
    fillCategoryMenu(categoryMenu);

    QMenu *tagsMenu = listMenu->addMenu(UIThemeManager::instance()->getIcon(u"tags"_s, u"view-categories"_s), tr("Ta&gs"));
    fillTagsMenu(tagsMenu);

    if (BitTorrent::Session::instance()->isQueueingSystemEnabled() && oneNotFinished)
    {
        QMenu *queueMenu = listMenu->addMenu(UIThemeManager::instance()->getIcon(u"queue"_s, u"queued"_s), tr("&Queue"));
        queueMenu->addAction(actionTopQueuePos);
        queueMenu->addAction(actionIncreaseQueuePos);
        queueMenu->addAction(actionDecreaseQueuePos);
        queueMenu->addAction(actionBottomQueuePos);
    }

    QMenu *copySubMenu = listMenu->addMenu(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("&Copy"));
    copySubMenu->addAction(actionCopyName);
    copySubMenu->addAction(actionCopyHash1);
    actionCopyHash1->setEnabled(hasInfohashV1);
    copySubMenu->addAction(actionCopyHash2);
    actionCopyHash2->setEnabled(hasInfohashV2);
    copySubMenu->addAction(actionCopyMagnetLink);
    copySubMenu->addAction(actionCopyID);
    copySubMenu->addAction(actionCopyComment);
    copySubMenu->addAction(actionCopyContentPath);
    listMenu->addSeparator();

    listMenu->addAction(actionTorrentOptions);
    listMenu->addAction(actionSetTorrentPath);
    if (selectedIndexes.size() == 1)
    {
        listMenu->addAction(actionRename);
        listMenu->addAction(actionManageContent);
    }
    listMenu->addAction(actionEditTracker);

    actionAutoTMM->setCheckState(allSameAutoTMM
        ? (firstAutoTMM ? Qt::Checked : Qt::Unchecked)
        : Qt::PartiallyChecked);
    listMenu->addAction(actionAutoTMM);

    if (oneHasMetadata)
        listMenu->addAction(actionForceRecheck);
    // We can not force reannounce torrents that are stopped/errored/checking/missing files/queued.
    // We may already have the tracker list from magnet url. So we can force reannounce torrents without metadata anyway.
    listMenu->addAction(actionForceReannounce);
    actionForceReannounce->setEnabled(oneCanForceReannounce);
    if (!oneCanForceReannounce)
        actionForceReannounce->setToolTip(tr("Can not force reannounce if torrent is Stopped/Queued/Errored/Checking"));

    if (!oneNotFinished && oneHasMetadata)
    {
        actionSuperSeedingMode->setCheckState(allSameSuperSeeding
            ? (superSeedingMode ? Qt::Checked : Qt::Unchecked)
            : Qt::PartiallyChecked);
        listMenu->addAction(actionSuperSeedingMode);
    }

    actionExportTorrent->setToolTip(tr("Exported torrent is not necessarily the same as the imported"));
    listMenu->addAction(actionExportTorrent);
    listMenu->addSeparator();

    listMenu->addAction(actionDelete);
    listMenu->addAction(actionDeleteContent);
    listMenu->setProperty("dangerText", actionDeleteContent->text());

    // The shortcuts belong to other actions, so here they are only text
    const auto showShortcut = [](QAction *action, const QKeySequence &shortcut)
    {
        action->setText(action->text() + u'\t' + shortcut.toString(QKeySequence::NativeText));
    };
    showShortcut(actionStart, (Qt::CTRL | Qt::Key_S));
    showShortcut(actionStop, (Qt::CTRL | Qt::Key_P));
    showShortcut(actionRename, Qt::Key_F2);
    showShortcut(actionDelete, Utils::KeySequence::deleteItem());
    showShortcut(actionDeleteContent, Utils::KeySequence::permanentlyDeleteItem());

    listMenu->popup(position);
}

void TransferListWidget::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    qDebug("CURRENT CHANGED");

    // Call base class to ensure Qt's accessibility system is notified of focus changes.
    // This is critical for screen readers to announce the currently selected torrent.
    // Without this call, users relying on assistive technologies cannot effectively
    // navigate the torrent list with keyboard arrow keys.
    QTreeView::currentChanged(current, previous);

    BitTorrent::Torrent *torrent = nullptr;
    if (current.isValid())
    {
        torrent = m_listModel->torrentHandle(mapToSource(current));
        // Fix scrolling to the lowermost visible torrent
        QMetaObject::invokeMethod(this, [this, current] { scrollTo(current); }, Qt::QueuedConnection);
    }
    emit currentTorrentChanged(torrent);
}

void TransferListWidget::selectionChanged(const QItemSelection &selected, const QItemSelection &deselected)
{
    QTreeView::selectionChanged(selected, deselected);
    m_header->updateCheckState();
    emit selectionCountChanged(static_cast<int>(selectionModel()->selectedRows().size()));
}

QModelIndex TransferListWidget::checkBoxIndexAt(const QPoint &pos) const
{
    const QModelIndex index = indexAt(pos);
    if (!index.isValid() || (index.column() != TransferListDelegate::firstVisibleColumn(header())))
        return {};

    // The whole height of the row belongs to the checkbox, so it is easy to hit
    const QRect rect = TransferListDelegate::checkBoxRect(visualRect(index), layoutDirection());
    return ((pos.x() >= (rect.left() - 8)) && (pos.x() <= (rect.right() + 8))) ? index : QModelIndex();
}

void TransferListWidget::mousePressEvent(QMouseEvent *event)
{
    if ((event->button() == Qt::LeftButton) && !(event->modifiers() & Qt::ShiftModifier))
    {
        if (const QModelIndex index = checkBoxIndexAt(event->position().toPoint()); index.isValid())
        {
            m_isCheckBoxPressed = true;
            setFocus(Qt::MouseFocusReason);
            selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
            selectionModel()->select(index, (QItemSelectionModel::Toggle | QItemSelectionModel::Rows));
            return;
        }
    }

    QTreeView::mousePressEvent(event);
}

void TransferListWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_isCheckBoxPressed)
    {
        m_isCheckBoxPressed = false;
        return;
    }

    QTreeView::mouseReleaseEvent(event);
}

void TransferListWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Two quick clicks on a checkbox are two clicks
    if ((event->button() == Qt::LeftButton) && checkBoxIndexAt(event->position().toPoint()).isValid())
    {
        mousePressEvent(event);
        return;
    }

    QTreeView::mouseDoubleClickEvent(event);
}

void TransferListWidget::resizeEvent(QResizeEvent *event)
{
    QTreeView::resizeEvent(event);
    fitColumns();
}

void TransferListWidget::applyCategoryFilter(const QString &category)
{
    if (category.isNull())
        m_sortFilterModel->disableCategoryFilter();
    else
        m_sortFilterModel->setCategoryFilter(category);
}

void TransferListWidget::applyTagFilter(const std::optional<Tag> &tag)
{
    if (!tag)
        m_sortFilterModel->disableTagFilter();
    else
        m_sortFilterModel->setTagFilter(*tag);
}

void TransferListWidget::applyTrackerFilter(const std::optional<QString> &trackerHost)
{
    m_sortFilterModel->setTrackerFilter(trackerHost);
}

void TransferListWidget::applyAnnounceStatusFilter(const std::optional<BitTorrent::TorrentAnnounceStatus> &announceStatus)
{
    m_sortFilterModel->setAnnounceStatusFilter(announceStatus);
}

bool TransferListWidget::selectTorrent(BitTorrent::Torrent *torrent)
{
    for (int row = 0; row < m_sortFilterModel->rowCount(); ++row)
    {
        const QModelIndex index = m_sortFilterModel->index(row, TransferListModel::TR_NAME);
        if (m_listModel->torrentHandle(mapToSource(index)) != torrent)
            continue;

        selectionModel()->setCurrentIndex(index, (QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows));
        scrollTo(index);
        setFocus();
        return true;
    }
    return false;
}

void TransferListWidget::applyFilter(const QString &name, const TransferListModel::Column &type)
{
    m_sortFilterModel->setFilterKeyColumn(type);
    const QString pattern = (Preferences::instance()->getRegexAsFilteringPatternForTransferList()
                ? name : Utils::String::wildcardToRegexPattern(name));
    m_sortFilterModel->setFilterRegularExpression(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption));
}

void TransferListWidget::applyStatusFilter(const int filterIndex)
{
    const auto filterType = static_cast<TorrentFilter::Status>(filterIndex);
    m_sortFilterModel->setStatusFilter(((filterType >= TorrentFilter::All) && (filterType < TorrentFilter::_Count)) ? filterType : TorrentFilter::All);
}

void TransferListWidget::saveSettings()
{
    if (m_isFittingColumns)
        return;

    // A column that has no room now is still a visible column in the settings
    m_isFittingColumns = true;
    for (const int column : asConst(m_columnsWithoutRoom))
        setColumnHidden(column, false);
    Preferences::instance()->setTransHeaderState(header()->saveState());
    for (const int column : asConst(m_columnsWithoutRoom))
        setColumnHidden(column, true);
    m_isFittingColumns = false;
}

bool TransferListWidget::loadSettings()
{
    return header()->restoreState(Preferences::instance()->getTransHeaderState());
}

void TransferListWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (const QMimeData *data = event->mimeData(); data->hasText() || data->hasUrls())
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void TransferListWidget::dragMoveEvent(QDragMoveEvent *event)
{
    event->acceptProposedAction();  // required, otherwise we won't get `dropEvent`
}

void TransferListWidget::dropEvent(QDropEvent *event)
{
    event->acceptProposedAction();

    QStringList files;

    const QMimeData *mimeData = event->mimeData();
    if (mimeData->hasText())
    {
        const QString text = mimeData->text();
        const QList<QStringView> parts = QStringView(text).split(u'\n', Qt::SkipEmptyParts);
        files.reserve(parts.size());

        for (const QStringView part : parts)
        {
            const QStringView partTrimmed = part.trimmed();
            if (partTrimmed.isEmpty())
                continue;

            const QString file = partTrimmed.toString();
            const QUrl url {file};
            files.append(url.isLocalFile() ? url.toLocalFile() : file);
        }
    }
    else if (mimeData->hasUrls())
    {
        const QList<QUrl> urls = mimeData->urls();
        files.reserve(urls.size());

        for (const QUrl &url : urls)
        {
            if (url.isEmpty())
                continue;

            files.append(url.isLocalFile()
                ? url.toLocalFile()
                : url.toString(QUrl::EncodeSpaces));  // otherwise it will decode spaces
        }
    }

    // differentiate ".torrent" files/links & magnet links from others
    QStringList torrentFiles, otherFiles;
    torrentFiles.reserve(files.size());
    otherFiles.reserve(files.size());
    for (const QString &file : asConst(files))
    {
        if (Utils::Misc::isTorrentLink(file))
            torrentFiles << file;
        else
            otherFiles << file;
    }

    // Download torrents
    if (!torrentFiles.isEmpty())
    {
        app()->addTorrentManager()->addTorrents(torrentFiles);

        return;
    }

    // Create torrent
    for (const QString &file : asConst(otherFiles))
    {
        auto torrentCreator = new TorrentCreatorDialog(this, Path(file));
        torrentCreator->setAttribute(Qt::WA_DeleteOnClose);
        torrentCreator->show();

        // currently only handle the first entry
        // this is a stub that can be expanded later to create many torrents at once
        break;
    }
}

void TransferListWidget::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ShiftModifier)
    {
        // Shift + scroll = horizontal scroll
        event->accept();
        QWheelEvent scrollHEvent {event->position(), event->globalPosition()
            , event->pixelDelta(), event->angleDelta().transposed(), event->buttons()
            , event->modifiers(), event->phase(), event->inverted(), event->source()};
        QTreeView::wheelEvent(&scrollHEvent);
        return;
    }

    QTreeView::wheelEvent(event);  // event delegated to base class
}

bool TransferListWidget::previewTorrentFile(const BitTorrent::Torrent *torrent, const int fileIndex, QWidget *errorParent)
{
    // Flush data
    torrent->flushCache();

    const Path path = torrent->actualStorageLocation() / torrent->actualFilePath(fileIndex);
    if (!path.exists())
    {
        QMessageBox::critical(errorParent, tr("Preview impossible")
            , tr("Sorry, we can't preview this file: \"%1\".").arg(path.toString()));
        return false;
    }

    // Qt::QueuedConnection is required to prevent a bug on wayland compositors where the preview won't open.
    // It occurs when the window focus shifts immediately after TransferListWidget::previewFile has been called.
    QMetaObject::invokeMethod(this, [this, path] { previewFile(path); }, Qt::QueuedConnection);
    return true;
}

void TransferListWidget::openPreviewSelectDialog(const BitTorrent::Torrent *torrent)
{
    int previewableFileIndex = -1;
    bool hasMultiplePreviewableFiles = false;
    for (int i = 0; i < torrent->filesCount(); ++i)
    {
        if (!Utils::Misc::isPreviewable(torrent->filePath(i)))
            continue;

        if (previewableFileIndex >= 0)
        {
            hasMultiplePreviewableFiles = true;
            break;
        }

        previewableFileIndex = i;
    }

    if (previewableFileIndex < 0)
        return;

    if (!hasMultiplePreviewableFiles)
    {
        previewTorrentFile(torrent, previewableFileIndex, this);
        return;
    }

    auto *dialog = new PreviewSelectDialog(this, torrent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &PreviewSelectDialog::fileSelected, this, [this, dialog, torrentID = torrent->id()](const int fileIndex)
    {
        const BitTorrent::Torrent *selectedTorrent = BitTorrent::Session::instance()->getTorrent(torrentID);
        if (!selectedTorrent)
        {
            dialog->reject();
            return;
        }

        if (previewTorrentFile(selectedTorrent, fileIndex, dialog))
            dialog->accept();
    });
    dialog->show();
}
