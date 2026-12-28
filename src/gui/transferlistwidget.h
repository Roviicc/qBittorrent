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

#pragma once

#include <functional>

#include <QtContainerFwd>
#include <QPointer>
#include <QSet>
#include <QTreeView>

#include "base/bittorrent/infohash.h"
#include "base/settingvalue.h"
#include "guiapplicationcomponent.h"
#include "transferlistmodel.h"

class Path;
class QMenu;
class Toast;
class TransferListDelegate;
class TransferListHeader;
class TransferListSortModel;

namespace BitTorrent
{
    class Torrent;
}

enum class CopyInfohashPolicy
{
    Version1,
    Version2
};

class TransferListWidget final : public GUIApplicationComponent<QTreeView>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TransferListWidget)

public:
    TransferListWidget(IGUIApplication *app, QWidget *parent);
    ~TransferListWidget() override;
    TransferListModel *getSourceModel() const;

    bool isCompact() const;
    void setCompact(bool value);

    // Adds an action per column that shows or hides it
    void fillColumnsMenu(QMenu *menu, const QList<int> &columns);
    void fillCategoryMenu(QMenu *menu);
    void fillTagsMenu(QMenu *menu);
    void popupListMenu(const QPoint &position);

public slots:
    void resizeColumnsToContents();
    void setSelectionCategory(const QString &category);
    void addSelectionTag(const Tag &tag);
    void removeSelectionTag(const Tag &tag);
    void clearSelectionTags();
    void setSelectedTorrentsLocation();
    QDialog *setTorrentsLocation(const QList<BitTorrent::Torrent *> &torrents);
    void pauseSession();
    void resumeSession();
    void startSelectedTorrents();
    void forceStartSelectedTorrents();
    void startVisibleTorrents();
    void forceStartVisibleTorrents();
    void stopSelectedTorrents();
    void stopVisibleTorrents();
    void softDeleteSelectedTorrents();
    void permDeleteSelectedTorrents();
    void deleteVisibleTorrents();
    // Removes the torrents that can still be brought back with Undo
    void finishRemoval();
    void increaseQueuePosSelectedTorrents();
    void decreaseQueuePosSelectedTorrents();
    void topQueuePosSelectedTorrents();
    void bottomQueuePosSelectedTorrents();
    void copySelectedMagnetURIs() const;
    void copySelectedNames() const;
    void copyContentPaths() const;
    void copySelectedInfohashes(CopyInfohashPolicy policy) const;
    void copySelectedIDs() const;
    void copySelectedComments() const;
    void openSelectedTorrentsFolder();
    static void openDestinationFolder(const BitTorrent::Torrent *torrent);
    void editTorrentTrackers();
    void recheckSelectedTorrents();
    void reannounceSelectedTorrents();
    void setTorrentOptions();
    void previewSelectedTorrents();
    void hideQueuePosColumn(bool hide);
    // Returns false if a filter hides the torrent
    bool selectTorrent(BitTorrent::Torrent *torrent);
    void applyFilter(const QString &name, const TransferListModel::Column &type);
    void applyStatusFilter(int filterIndex);
    void applyCategoryFilter(const QString &category);
    void applyTagFilter(const std::optional<Tag> &tag);
    void applyTrackerFilter(const std::optional<QString> &trackerHost);
    void applyAnnounceStatusFilter(const std::optional<BitTorrent::TorrentAnnounceStatus> &announceStatus);
    void previewFile(const Path &filePath);
    void renameSelectedTorrent();

signals:
    void currentTorrentChanged(BitTorrent::Torrent *torrent);
    void selectionCountChanged(int count);
    void visibleTorrentsCountChanged();
    void detailsRequested();

private slots:
    void torrentDoubleClicked();
    void displayListMenu();
    void displayColumnHeaderMenu();
    void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;
    void selectionChanged(const QItemSelection &selected, const QItemSelection &deselected) override;
    void setSelectedTorrentsSuperSeeding(bool enabled) const;
    void setSelectedTorrentsSequentialDownload(bool enabled) const;
    void setSelectedFirstLastPiecePrio(bool enabled) const;
    void setSelectedAutoTMMEnabled(bool enabled);
    void askNewCategoryForSelection();
    void saveSettings();

private:
    void deleteSelectedTorrents(bool deleteLocalFiles);
    void confirmRemoval(const QList<BitTorrent::Torrent *> &torrents, bool deleteLocalFiles);
    void removeTorrents(const QList<BitTorrent::TorrentID> &torrentIDs, bool deleteLocalFiles);
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    QModelIndex checkBoxIndexAt(const QPoint &pos) const;
    void setColumnShown(int column, bool shown);
    bool isColumnShown(int column) const;
    // Gives the free width to the name and hides less important columns if there is not enough width
    void fitColumns();
    void openPreviewSelectDialog(const BitTorrent::Torrent *torrent);
    bool previewTorrentFile(const BitTorrent::Torrent *torrent, int fileIndex, QWidget *errorParent);
    QModelIndex mapToSource(const QModelIndex &index) const;
    QModelIndexList mapToSource(const QModelIndexList &indexes) const;
    QModelIndex mapFromSource(const QModelIndex &index) const;
    bool loadSettings();
    QList<BitTorrent::Torrent *> getSelectedTorrents() const;
    void askAddTagsForSelection();
    void manageTorrentContent();
    void exportTorrent();
    void confirmRemoveAllTagsForSelection();
    TagSet askTagsForSelection(const QString &dialogTitle);
    void applyToSelectedTorrents(const std::function<void (BitTorrent::Torrent *const)> &fn);
    QList<BitTorrent::Torrent *> getVisibleTorrents() const;
    int visibleColumnsCount() const;

    TransferListModel *m_listModel = nullptr;
    TransferListSortModel *m_sortFilterModel = nullptr;
    TransferListDelegate *m_delegate = nullptr;
    TransferListHeader *m_header = nullptr;
    // Columns that the user wants to see, but there is no room for them now
    QSet<int> m_columnsWithoutRoom;
    bool m_isFittingColumns = false;
    bool m_isCheckBoxPressed = false;
    SettingValue<bool> m_storeCompact;
    QList<BitTorrent::TorrentID> m_removedTorrents;
    QPointer<Toast> m_removalToast;
};
