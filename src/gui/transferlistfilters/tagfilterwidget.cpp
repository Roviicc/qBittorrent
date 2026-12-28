/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2017  Tony Gregerson <tony.gregerson@gmail.com>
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

#include "tagfilterwidget.h"

#include <QMenu>
#include <QMessageBox>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "gui/autoexpandabledialog.h"
#include "gui/design/feedback.h"
#include "gui/design/filterlistbehavior.h"
#include "gui/design/sidebaritemdelegate.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "tagfiltermodel.h"
#include "tagfilterproxymodel.h"

namespace
{
    std::optional<Tag> getTagFilter(const TagFilterProxyModel *const model, const QModelIndex &index)
    {
        if (!index.isValid() || (index.row() == 0))
            return std::nullopt; // All tags

        if (model->isSpecialItem(index))
            return Tag();  // Untagged

        return model->tag(index);
    }
}

TagFilterWidget::TagFilterWidget(QWidget *parent)
    : QTreeView(parent)
{
    auto *proxyModel = new TagFilterProxyModel(this);
    proxyModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    proxyModel->setSourceModel(new TagFilterModel(this));
    setModel(proxyModel);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setUniformRowHeights(true);
    setHeaderHidden(true);
    setItemDelegate(new SidebarItemDelegate(this));
    viewport()->setAutoFillBackground(false);
    setIconSize(Utils::Gui::smallIconSize());
#if defined(Q_OS_MACOS)
    setAttribute(Qt::WA_MacShowFocusRect, false);
#endif
    setIndentation(0);
    setContextMenuPolicy(Qt::CustomContextMenu);
    sortByColumn(0, Qt::AscendingOrder);
    setCurrentIndex(model()->index(0, 0));
    new FilterListBehavior(this);

    connect(this, &TagFilterWidget::collapsed, this, &TagFilterWidget::callUpdateGeometry);
    connect(this, &TagFilterWidget::expanded, this, &TagFilterWidget::callUpdateGeometry);
    connect(this, &TagFilterWidget::customContextMenuRequested, this, &TagFilterWidget::showMenu);
    connect(selectionModel(), &QItemSelectionModel::currentRowChanged, this
            , &TagFilterWidget::onCurrentRowChanged);
    connect(model(), &QAbstractItemModel::modelReset, this, &TagFilterWidget::callUpdateGeometry);
}

std::optional<Tag> TagFilterWidget::currentTag() const
{
    QModelIndex current;
    const auto selectedRows = selectionModel()->selectedRows();
    if (!selectedRows.isEmpty())
        current = selectedRows.first();

    return getTagFilter(static_cast<TagFilterProxyModel *>(model()), current);
}

void TagFilterWidget::onCurrentRowChanged(const QModelIndex &current, [[maybe_unused]] const QModelIndex &previous)
{
    emit tagChanged(getTagFilter(static_cast<TagFilterProxyModel *>(model()), current));
}

void TagFilterWidget::showMenu()
{
    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("Add tag...")
        , this, &TagFilterWidget::addTag);

    const auto selectedRows = selectionModel()->selectedRows();
    if (!selectedRows.empty() && !static_cast<TagFilterProxyModel *>(model())->isSpecialItem(selectedRows.first()))
    {
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Remove tag")
            , this, &TagFilterWidget::removeTag);
    }

    menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Remove unused tags")
        , this, &TagFilterWidget::removeUnusedTags);
    menu->addSeparator();
    menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("Start torrents")
        , this, &TagFilterWidget::actionStartTorrentsTriggered);
    menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start-forced"_s, u"media-playback-start"_s), tr("Force start torrents")
        , this, &TagFilterWidget::actionForceStartTorrentsTriggered);
    menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Stop torrents")
        , this, &TagFilterWidget::actionStopTorrentsTriggered);
    menu->addAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("Remove torrents")
        , this, &TagFilterWidget::actionDeleteTorrentsTriggered);

    menu->popup(QCursor::pos());
}

void TagFilterWidget::callUpdateGeometry()
{
    updateGeometry();
}

QSize TagFilterWidget::sizeHint() const
{
    return
    {
        // Width should be exactly the width of the content
        sizeHintForColumn(0),
        // Height should be exactly the height of the content. The first row is hidden.
        (sizeHintForRow(1) * (model()->rowCount() - 1)),
    };
}

QSize TagFilterWidget::minimumSizeHint() const
{
    QSize size = sizeHint();
    size.setWidth(6);
    return size;
}

void TagFilterWidget::rowsInserted(const QModelIndex &parent, int start, int end)
{
    QTreeView::rowsInserted(parent, start, end);
    updateGeometry();
}

Tag TagFilterWidget::askTagName()
{
    const std::optional<QString> name = AutoExpandableDialog::getValidText(this, tr("Add tag"), tr("Tag:"), {}
            , [](const QString &text) -> QString
    {
        const Tag tag {text.trimmed()};
        if (tag.isEmpty())
            return {};
        if (!tag.isValid())
            return tr("Tag name '%1' is invalid").arg(tag.toString());
        if (BitTorrent::Session::instance()->tags().contains(tag))
            return tr("Tag name already exists.");
        return {};
    });

    return Tag(name.value_or(QString()).trimmed());
}

void TagFilterWidget::addTag()
{
    if (const Tag tag = askTagName(); !tag.isEmpty())
        BitTorrent::Session::instance()->addTag(tag);
}

void TagFilterWidget::removeTag()
{
    const auto selectedRows = selectionModel()->selectedRows();
    if (!selectedRows.empty() && !static_cast<TagFilterProxyModel *>(model())->isSpecialItem(selectedRows.first()))
    {
        const Tag tag = static_cast<TagFilterProxyModel *>(model())->tag(selectedRows.first());
        QList<BitTorrent::TorrentID> torrentIDs;
        for (const BitTorrent::Torrent *torrent : asConst(BitTorrent::Session::instance()->torrents()))
        {
            if (torrent->hasTag(tag))
                torrentIDs.append(torrent->id());
        }

        BitTorrent::Session::instance()->removeTag(tag);
        updateGeometry();

        Toast::showRemoved(this, Toast::removedText(tag.toString()), [tag, torrentIDs]
        {
            auto *session = BitTorrent::Session::instance();
            session->addTag(tag);
            for (const BitTorrent::TorrentID &id : torrentIDs)
            {
                if (BitTorrent::Torrent *torrent = session->getTorrent(id))
                    torrent->addTag(tag);
            }
        });
    }
}

void TagFilterWidget::removeUnusedTags()
{
    auto *session = BitTorrent::Session::instance();
    QList<Tag> removedTags;
    for (const Tag &tag : asConst(session->tags()))
    {
        if (model()->data(static_cast<TagFilterProxyModel *>(model())->index(tag), Qt::UserRole) == 0)
        {
            session->removeTag(tag);
            removedTags.append(tag);
        }
    }
    updateGeometry();

    if (removedTags.isEmpty())
        return;
    const QString text = (removedTags.size() == 1) ? Toast::removedText(removedTags.first().toString())
            : tr("Removed %1 tags.").arg(removedTags.size());
    Toast::showRemoved(this, text, [removedTags]
    {
        for (const Tag &tag : removedTags)
            BitTorrent::Session::instance()->addTag(tag);
    });
}
