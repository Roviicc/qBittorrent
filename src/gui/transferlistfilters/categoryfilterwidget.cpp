/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2016-2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include "categoryfilterwidget.h"

#include <QMap>
#include <QMenu>

#include "base/bittorrent/categoryoptions.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "gui/design/feedback.h"
#include "gui/design/filterlistbehavior.h"
#include "gui/design/sidebaritemdelegate.h"
#include "gui/torrentcategorydialog.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "categoryfiltermodel.h"
#include "categoryfilterproxymodel.h"

namespace
{
    QString getCategoryFilter(const CategoryFilterProxyModel *const model, const QModelIndex &index)
    {
        QString categoryFilter; // Defaults to All
        if (index.isValid())
        {
            if (!model->isSpecialItem(index))
                categoryFilter = model->categoryName(index);
            else if (index.row() > 0)
                categoryFilter = u""_s; // Uncategorized
        }

        return categoryFilter;
    }

    // Everything that is needed to bring categories back
    struct RemovedCategories
    {
        struct TorrentState
        {
            BitTorrent::TorrentID id;
            QString category;
            bool isAutoTMMEnabled = false;
        };

        // The parent categories come first
        QMap<QString, BitTorrent::CategoryOptions> options;
        QList<TorrentState> torrents;

        static RemovedCategories collect(const QString &name)
        {
            const auto *session = BitTorrent::Session::instance();
            const auto isRemoved = [&name](const QString &category)
            {
                return (category == name) || category.startsWith(name + u'/');
            };

            RemovedCategories result;
            for (const QString &category : asConst(session->categories()))
            {
                if (isRemoved(category))
                    result.options.insert(category, session->categoryOptions(category));
            }
            for (const BitTorrent::Torrent *torrent : asConst(session->torrents()))
            {
                if (const QString category = torrent->category(); isRemoved(category))
                    result.torrents.append({torrent->id(), category, torrent->isAutoTMMEnabled()});
            }
            return result;
        }

        void restore() const
        {
            auto *session = BitTorrent::Session::instance();
            for (const auto &[category, categoryOptions] : options.asKeyValueRange())
                session->addCategory(category, categoryOptions);
            for (const TorrentState &state : torrents)
            {
                if (BitTorrent::Torrent *torrent = session->getTorrent(state.id))
                {
                    torrent->setCategory(state.category);
                    torrent->setAutoTMMEnabled(state.isAutoTMMEnabled);
                }
            }
        }
    };
}

CategoryFilterWidget::CategoryFilterWidget(QWidget *parent)
    : QTreeView(parent)
{
    auto *proxyModel = new CategoryFilterProxyModel(this);
    proxyModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    proxyModel->setSourceModel(new CategoryFilterModel(this));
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
#ifdef Q_OS_MACOS
    setAttribute(Qt::WA_MacShowFocusRect, false);
#endif
    setContextMenuPolicy(Qt::CustomContextMenu);
    sortByColumn(0, Qt::AscendingOrder);
    setCurrentIndex(model()->index(0, 0));
    new FilterListBehavior(this);

    connect(this, &QTreeView::collapsed, this, &CategoryFilterWidget::callUpdateGeometry);
    connect(this, &QTreeView::expanded, this, &CategoryFilterWidget::callUpdateGeometry);
    connect(this, &QWidget::customContextMenuRequested, this, &CategoryFilterWidget::showMenu);
    connect(selectionModel(), &QItemSelectionModel::currentRowChanged
            , this, &CategoryFilterWidget::onCurrentRowChanged);
    connect(model(), &QAbstractItemModel::rowsRemoved, this, [this]
    {
        adjustIndentation();
        updateGeometry();
    });
    connect(model(), &QAbstractItemModel::modelReset, this, [this]
    {
        adjustIndentation();
        updateGeometry();
    });

    adjustIndentation();
}

QString CategoryFilterWidget::currentCategory() const
{
    QModelIndex current;
    const auto selectedRows = selectionModel()->selectedRows();
    if (!selectedRows.isEmpty())
        current = selectedRows.first();

    return getCategoryFilter(static_cast<CategoryFilterProxyModel *>(model()), current);
}

void CategoryFilterWidget::onCurrentRowChanged(const QModelIndex &current, [[maybe_unused]] const QModelIndex &previous)
{
    emit categoryChanged(getCategoryFilter(static_cast<CategoryFilterProxyModel *>(model()), current));
}

void CategoryFilterWidget::showMenu()
{
    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("Add category...")
        , this, &CategoryFilterWidget::addCategory);

    const auto selectedRows = selectionModel()->selectedRows();
    if (!selectedRows.empty() && !static_cast<CategoryFilterProxyModel *>(model())->isSpecialItem(selectedRows.first()))
    {
        menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("Add subcategory...")
            , this, &CategoryFilterWidget::addSubcategory);
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s, u"document-edit"_s), tr("Edit category...")
            , this, &CategoryFilterWidget::editCategory);
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Remove category")
            , this, &CategoryFilterWidget::removeCategory);
    }

    menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Remove unused categories")
        , this, &CategoryFilterWidget::removeUnusedCategories);
    menu->addSeparator();
    menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("Start torrents")
        , this, &CategoryFilterWidget::actionStartTorrentsTriggered);
    menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start-forced"_s, u"media-playback-start"_s), tr("Force start torrents")
        , this, &CategoryFilterWidget::actionForceStartTorrentsTriggered);
    menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Stop torrents")
        , this, &CategoryFilterWidget::actionStopTorrentsTriggered);
    menu->addAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("Remove torrents")
        , this, &CategoryFilterWidget::actionDeleteTorrentsTriggered);

    menu->popup(QCursor::pos());
}

void CategoryFilterWidget::callUpdateGeometry()
{
    updateGeometry();
}

QSize CategoryFilterWidget::sizeHint() const
{
    // The sizeHint must depend on viewportSizeHint,
    // otherwise widget will not correctly adjust the
    // size when subcategories are used.
    const QSize viewportSize {viewportSizeHint()};
    return
    {
        viewportSize.width(),
        viewportSize.height()
    };
}

QSize CategoryFilterWidget::minimumSizeHint() const
{
    QSize size = sizeHint();
    size.setWidth(6);
    return size;
}

void CategoryFilterWidget::rowsInserted(const QModelIndex &parent, const int start, const int end)
{
    QTreeView::rowsInserted(parent, start, end);

    if (parent.isValid())
        adjustIndentation();

    // Expand all parents if the parent(s) of the node are not expanded.
    QModelIndex p = parent;
    while (p.isValid())
    {
        if (!isExpanded(p))
            expand(p);
        p = model()->parent(p);
    }

    updateGeometry();
}

bool CategoryFilterWidget::hasAnySubcategory() const
{
    const int rowCount = model()->rowCount();
    for (int row = 0; row < rowCount; ++row)
    {
        if (model()->hasChildren(model()->index(row, 0)))
            return true;
    }

    return false;
}

void CategoryFilterWidget::adjustIndentation()
{
    if (hasAnySubcategory())
        resetIndentation();
    else
        setIndentation(0);
}

void CategoryFilterWidget::addCategory()
{
    TorrentCategoryDialog::createCategory(this);
}

void CategoryFilterWidget::addSubcategory()
{
    TorrentCategoryDialog::createCategory(this, currentCategory());
}

void CategoryFilterWidget::editCategory()
{
    TorrentCategoryDialog::editCategory(this, currentCategory());
}

void CategoryFilterWidget::removeCategory()
{
    const auto selectedRows = selectionModel()->selectedRows();
    if (!selectedRows.empty() && !static_cast<CategoryFilterProxyModel *>(model())->isSpecialItem(selectedRows.first()))
    {
        const QString name = static_cast<CategoryFilterProxyModel *>(model())->categoryName(selectedRows.first());
        const RemovedCategories removed = RemovedCategories::collect(name);
        BitTorrent::Session::instance()->removeCategory(name);
        updateGeometry();

        const qsizetype subcategoriesCount = removed.options.size() - 1;
        const QString text = (subcategoriesCount <= 0) ? Toast::removedText(name)
                : (subcategoriesCount == 1) ? tr("Removed “%1” and 1 subcategory.").arg(name)
                        : tr("Removed “%1” and %2 subcategories.").arg(name, QString::number(subcategoriesCount));
        Toast::showRemoved(this, text, [removed] { removed.restore(); });
    }
}

void CategoryFilterWidget::removeUnusedCategories()
{
    auto *session = BitTorrent::Session::instance();
    RemovedCategories removed;
    for (const QString &category : asConst(session->categories()))
    {
        if (model()->data(static_cast<CategoryFilterProxyModel *>(model())->index(category), Qt::UserRole) == 0)
        {
            const RemovedCategories removedCategory = RemovedCategories::collect(category);
            removed.options.insert(removedCategory.options);
            removed.torrents.append(removedCategory.torrents);
            session->removeCategory(category);
        }
    }
    updateGeometry();

    if (removed.options.isEmpty())
        return;
    const QString text = (removed.options.size() == 1) ? Toast::removedText(removed.options.firstKey())
            : tr("Removed %1 categories.").arg(removed.options.size());
    Toast::showRemoved(this, text, [removed] { removed.restore(); });
}
