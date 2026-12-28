/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2017-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2010  Christophe Dumez <chris@qbittorrent.org>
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

#include "feedlistwidget.h"

#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHeaderView>
#include <QPixmap>
#include <QTreeWidgetItem>

#include "base/global.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_feed.h"
#include "base/rss/rss_folder.h"
#include "base/rss/rss_session.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/design/sidebaritemdelegate.h"

namespace
{
    const int FOLDER_INDENTATION = 16;

    enum class ItemTag
    {
        RegularItem = 0,
        UnreadArticlesItem,
        AllArticlesItem
    };

    enum
    {
        ItemTagRole = Qt::UserRole + 1
    };

    class FeedListItem final : public QTreeWidgetItem
    {
    public:
        using QTreeWidgetItem::QTreeWidgetItem;

    private:
        bool operator<(const QTreeWidgetItem &other) const override
        {
            const auto lhsItemTag = data(0, ItemTagRole).value<ItemTag>();
            const auto rhsItemTag = other.data(0, ItemTagRole).value<ItemTag>();

            if (lhsItemTag == rhsItemTag)
                return QTreeWidgetItem::operator<(other);

            const int order = treeWidget()->header()->sortIndicatorOrder();

            if (lhsItemTag == ItemTag::RegularItem)
                return (order != Qt::AscendingOrder);

            if (rhsItemTag == ItemTag::RegularItem)
                return (order == Qt::AscendingOrder);

            return ((order == Qt::AscendingOrder) ? (lhsItemTag < rhsItemTag) : (lhsItemTag > rhsItemTag));
        }
    };

    QIcon rssFeedIcon(const RSS::Feed *feed)
    {
        if (feed->isLoading())
            return Design::icon(u"refresh"_s);
        if (feed->hasError())
            return Design::icon(u"error-circle"_s, Design::Token::StatusError);

        const QPixmap pixmap {feed->iconPath().data()};
        return pixmap.isNull() ? Design::icon(u"rss"_s) : QIcon(pixmap);
    }

    void setItemData(QTreeWidgetItem *item, const QString &name, const int unreadCount)
    {
        item->setText(0, name);
        item->setToolTip(0, name);
        item->setData(0, SidebarItemDelegate::CountRole, unreadCount);
        // The number is only painted, so a screen reader needs it in the name
        item->setData(0, Qt::AccessibleTextRole, ((unreadCount > 0) ? u"%1 (%2)"_s.arg(name, QString::number(unreadCount)) : name));
    }
}

QString FeedListWidget::unreadItemName()
{
    // The number is shown separately
    return tr("Unread  (%1)").remove(u"(%1)"_s).trimmed();
}

FeedListWidget::FeedListWidget(QWidget *parent)
    : QTreeWidget(parent)
{
    setContextMenuPolicy(Qt::CustomContextMenu);
    setDragDropMode(QAbstractItemView::InternalMove);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setColumnCount(1);
    setHeaderHidden(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setIndentation(FOLDER_INDENTATION);
    setItemDelegate(new SidebarItemDelegate(this));
    viewport()->setAutoFillBackground(false);
#ifdef Q_OS_MACOS
    setAttribute(Qt::WA_MacShowFocusRect, false);
#endif

    connect(RSS::Session::instance(), &RSS::Session::itemAdded, this, &FeedListWidget::handleItemAdded);
    connect(RSS::Session::instance(), &RSS::Session::feedStateChanged, this, &FeedListWidget::handleFeedStateChanged);
    connect(RSS::Session::instance(), &RSS::Session::feedIconLoaded, this, &FeedListWidget::handleFeedIconLoaded);
    connect(RSS::Session::instance(), &RSS::Session::itemPathChanged, this, &FeedListWidget::handleItemPathChanged);
    connect(RSS::Session::instance(), &RSS::Session::itemAboutToBeRemoved, this, &FeedListWidget::handleItemAboutToBeRemoved);

    m_rssToTreeItemMapping[RSS::Session::instance()->rootFolder()] = invisibleRootItem();

    m_stickyItemAllArticles = new FeedListItem(this);
    m_stickyItemAllArticles->setData(0, Qt::UserRole, QVariant::fromValue(
            reinterpret_cast<intptr_t>(RSS::Session::instance()->rootFolder())));
    setItemData(m_stickyItemAllArticles, tr("All"), 0);
    m_stickyItemAllArticles->setData(0, Qt::DecorationRole, Design::icon(u"list"_s));
    m_stickyItemAllArticles->setData(0, ItemTagRole, QVariant::fromValue(ItemTag::AllArticlesItem));

    m_stickyItemUnreadArticles = new FeedListItem(this);
    m_stickyItemUnreadArticles->setData(0, Qt::UserRole, QVariant::fromValue(
            reinterpret_cast<intptr_t>(RSS::Session::instance()->rootFolder())));
    setItemData(m_stickyItemUnreadArticles, unreadItemName(), RSS::Session::instance()->rootFolder()->unreadCount());
    m_stickyItemUnreadArticles->setData(0, Qt::DecorationRole, Design::icon(u"list"_s));
    m_stickyItemUnreadArticles->setData(0, ItemTagRole, QVariant::fromValue(ItemTag::UnreadArticlesItem));

    connect(RSS::Session::instance()->rootFolder(), &RSS::Item::unreadCountChanged, this, &FeedListWidget::handleItemUnreadCountChanged);

    setSortingEnabled(false);
    fill(nullptr, RSS::Session::instance()->rootFolder());
    setSortingEnabled(true);
    sortByColumn(0, Qt::AscendingOrder);

    updateDecoration();
    connect(model(), &QAbstractItemModel::rowsInserted, this, &FeedListWidget::updateDecoration);
    connect(model(), &QAbstractItemModel::rowsRemoved, this, &FeedListWidget::updateDecoration);
}

QTreeWidgetItem *FeedListWidget::stickyItemAllArticles() const
{
    return m_stickyItemAllArticles;
}

QTreeWidgetItem *FeedListWidget::stickyItemUnreadArticles() const
{
    return m_stickyItemUnreadArticles;
}

bool FeedListWidget::isStickyItem(QTreeWidgetItem *item) const
{
    return item && (item->data(0, ItemTagRole).value<ItemTag>() != ItemTag::RegularItem);
}

void FeedListWidget::handleItemAdded(RSS::Item *rssItem)
{
    auto *parentItem = m_rssToTreeItemMapping.value(
                RSS::Session::instance()->itemByPath(RSS::Item::parentPath(rssItem->path())));
    createItem(rssItem, parentItem);
}

void FeedListWidget::handleFeedStateChanged(RSS::Feed *feed)
{
    QTreeWidgetItem *item = m_rssToTreeItemMapping.value(feed);
    Q_ASSERT(item);

    item->setData(0, Qt::DecorationRole, rssFeedIcon(feed));
}

void FeedListWidget::handleFeedIconLoaded(RSS::Feed *feed)
{
    if (!feed->isLoading() && !feed->hasError())
    {
        QTreeWidgetItem *item = m_rssToTreeItemMapping.value(feed);
        Q_ASSERT(item);

        item->setData(0, Qt::DecorationRole, rssFeedIcon(feed));
    }
}

void FeedListWidget::handleItemUnreadCountChanged(RSS::Item *rssItem)
{
    if (rssItem == RSS::Session::instance()->rootFolder())
    {
        setItemData(m_stickyItemUnreadArticles, unreadItemName(), rssItem->unreadCount());
    }
    else
    {
        QTreeWidgetItem *item = mapRSSItem(rssItem);
        Q_ASSERT(item);
        setItemData(item, rssItem->name(), rssItem->unreadCount());
    }
}

void FeedListWidget::handleItemPathChanged(RSS::Item *rssItem)
{
    QTreeWidgetItem *item = mapRSSItem(rssItem);
    Q_ASSERT(item);

    setItemData(item, rssItem->name(), rssItem->unreadCount());

    RSS::Item *parentRssItem = RSS::Session::instance()->itemByPath(RSS::Item::parentPath(rssItem->path()));
    QTreeWidgetItem *parentItem = mapRSSItem(parentRssItem);
    Q_ASSERT(parentItem);

    parentItem->addChild(item);
}

void FeedListWidget::handleItemAboutToBeRemoved(RSS::Item *rssItem)
{
    rssItem->disconnect(this);
    delete m_rssToTreeItemMapping.take(rssItem);

    // RSS Item is still valid in this slot so if it is the last
    // item we should prevent Unread list populating
    if (m_rssToTreeItemMapping.size() == 1)
        setCurrentItem(nullptr);
}

QList<QTreeWidgetItem *> FeedListWidget::getAllOpenedFolders(QTreeWidgetItem *parent) const
{
    QList<QTreeWidgetItem *> openedFolders;
    int nbChildren = (parent ? parent->childCount() : topLevelItemCount());
    for (int i = 0; i < nbChildren; ++i)
    {
        QTreeWidgetItem *item (parent ? parent->child(i) : topLevelItem(i));
        if (isFolder(item) && item->isExpanded())
        {
            QList<QTreeWidgetItem *> openedSubfolders = getAllOpenedFolders(item);
            if (!openedSubfolders.empty())
                openedFolders << openedSubfolders;
            else
                openedFolders << item;
        }
    }
    return openedFolders;
}

RSS::Item *FeedListWidget::getRSSItem(QTreeWidgetItem *item) const
{
    if (!item)
        return nullptr;

    return reinterpret_cast<RSS::Item *>(item->data(0, Qt::UserRole).value<intptr_t>());
}

QTreeWidgetItem *FeedListWidget::mapRSSItem(RSS::Item *rssItem) const
{
    return m_rssToTreeItemMapping.value(rssItem);
}

QString FeedListWidget::itemPath(QTreeWidgetItem *item) const
{
    return getRSSItem(item)->path();
}

bool FeedListWidget::isFeed(QTreeWidgetItem *item) const
{
    return qobject_cast<RSS::Feed *>(getRSSItem(item));
}

bool FeedListWidget::isFolder(QTreeWidgetItem *item) const
{
    return qobject_cast<RSS::Folder *>(getRSSItem(item));
}

void FeedListWidget::dragMoveEvent(QDragMoveEvent *event)
{
    QTreeWidget::dragMoveEvent(event);

    QTreeWidgetItem *item = itemAt(event->position().toPoint());
    if ((item == m_stickyItemAllArticles)  // Prohibit dropping onto global counter
        || (item == m_stickyItemUnreadArticles)  // Prohibit dropping onto global unread counter
        || selectedItems().contains(m_stickyItemAllArticles)  // Prohibit dragging of global counter
        || selectedItems().contains(m_stickyItemUnreadArticles)  // Prohibit dragging of global unread counter
        || (item && isFeed(item)))  // Prohibit dropping onto feeds
    {
        event->ignore();
    }
}

void FeedListWidget::dropEvent(QDropEvent *event)
{
    QTreeWidgetItem *destFolderItem = itemAt(event->position().toPoint());
    RSS::Folder *destFolder = (destFolderItem
                               ? static_cast<RSS::Folder *>(getRSSItem(destFolderItem))
                               : RSS::Session::instance()->rootFolder());

    // move as much items as possible
    for (QTreeWidgetItem *srcItem : asConst(selectedItems()))
    {
        auto *rssItem = getRSSItem(srcItem);
        std::ignore = RSS::Session::instance()->moveItem(rssItem, RSS::Item::joinPath(destFolder->path(), rssItem->name()));
    }

    QTreeWidget::dropEvent(event);
    if (destFolderItem)
        destFolderItem->setExpanded(true);
}

QTreeWidgetItem *FeedListWidget::createItem(RSS::Item *rssItem, QTreeWidgetItem *parentItem)
{
    auto *item = new FeedListItem;
    setItemData(item, rssItem->name(), rssItem->unreadCount());
    item->setData(0, Qt::UserRole, QVariant::fromValue(reinterpret_cast<intptr_t>(rssItem)));
    m_rssToTreeItemMapping[rssItem] = item;

    QIcon icon;
    if (auto *feed = qobject_cast<RSS::Feed *>(rssItem))
        icon = rssFeedIcon(feed);
    else
        icon = Design::icon(u"folder"_s);
    item->setData(0, Qt::DecorationRole, icon);

    connect(rssItem, &RSS::Item::unreadCountChanged, this, &FeedListWidget::handleItemUnreadCountChanged);

    if (!parentItem || (parentItem == m_stickyItemAllArticles) || (parentItem == m_stickyItemUnreadArticles))
        addTopLevelItem(item);
    else
        parentItem->addChild(item);

    return item;
}

void FeedListWidget::updateDecoration()
{
    // Without folders no space is needed for their arrows
    bool hasFolder = false;
    for (int i = 0; !hasFolder && (i < topLevelItemCount()); ++i)
        hasFolder = !isStickyItem(topLevelItem(i)) && isFolder(topLevelItem(i));
    setRootIsDecorated(hasFolder);
}

void FeedListWidget::fill(QTreeWidgetItem *parent, RSS::Folder *rssParent)
{
    for (auto *rssItem : asConst(rssParent->items()))
    {
        QTreeWidgetItem *item = createItem(rssItem, parent);
        // Recursive call if this is a folder.
        if (auto *folder = qobject_cast<RSS::Folder *>(rssItem))
            fill(item, folder);
    }
}
