/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023  Vladimir Golovnev <glassez@yandex.ru>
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

#include "trackerlistitemdelegate.h"

#include <QHelpEvent>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include "base/bittorrent/trackerentrystatus.h"
#include "base/global.h"
#include "gui/design/compactrow.h"
#include "trackerlistmodel.h"
#include "trackerlistwidget.h"

using Design::Token;

namespace
{
    const int ROW_PADDING = 8;

    Token stateToken(const QModelIndex &index)
    {
        const QVariant state = index.data(TrackerListModel::StateRole);
        if (!state.isValid())
            return Token::TextSecondary;
        return (static_cast<BitTorrent::TrackerEndpointState>(state.toInt()) == BitTorrent::TrackerEndpointState::Working)
                ? Token::StatusDownloading : Token::StatusError;
    }

    Design::CompactRow compactRow(const QModelIndex &index, const bool isExpanded)
    {
        const auto text = [&index](const int column) { return index.siblingAtColumn(column).data().toString(); };
        const auto value = [&index](const int column) { return index.siblingAtColumn(column).data(TrackerListModel::SortRole).toLongLong(); };
        const auto label = [&index](const int column) { return index.model()->headerData(column, Qt::Horizontal).toString(); };

        Design::CompactRow row;
        row.title = text(TrackerListModel::COL_URL);
        row.isTitleWrapped = true;
        if (const QString protocol = text(TrackerListModel::COL_PROTOCOL); !protocol.isEmpty())
            row.sideLines.append(label(TrackerListModel::COL_PROTOCOL) + u' ' + protocol);
        row.lines.append({text(TrackerListModel::COL_STATUS), stateToken(index)});
        if (const QString message = text(TrackerListModel::COL_MSG); !message.isEmpty())
            row.lines.append({message});
        if (value(TrackerListModel::COL_NEXT_ANNOUNCE) > 0)
            row.lines.append({label(TrackerListModel::COL_NEXT_ANNOUNCE) + u' ' + text(TrackerListModel::COL_NEXT_ANNOUNCE)});

        if (const QString tier = text(TrackerListModel::COL_TIER); !tier.isEmpty())
            row.sideLines.append(label(TrackerListModel::COL_TIER) + u' ' + tier);
        for (const int column : {TrackerListModel::COL_SEEDS, TrackerListModel::COL_PEERS})
        {
            if (value(column) >= 0)
                row.sideLines.append(label(column) + u' ' + text(column));
        }
        // A tracker can have several endpoints
        if (index.model()->hasChildren(index))
            row.lineIcon = isExpanded ? u"chevron-up"_s : u"chevron-down"_s;
        return row;
    }

    QRect contentRect(const QStyleOptionViewItem &option)
    {
        return option.rect.adjusted(ROW_PADDING, 0, -ROW_PADDING, 0);
    }
}

TrackerListItemDelegate::TrackerListItemDelegate(TrackerListWidget *view)
    : QStyledItemDelegate(view)
    , m_view {view}
{
    Q_ASSERT(m_view);
}

void TrackerListItemDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const
{
    QStyledItemDelegate::initStyleOption(option, index);

    if (index.parent().isValid() || !m_view->isExpanded(index.siblingAtColumn(0)))
        return;

    switch (index.column())
    {
    case TrackerListModel::COL_PEERS:
    case TrackerListModel::COL_SEEDS:
    case TrackerListModel::COL_LEECHES:
    case TrackerListModel::COL_TIMES_DOWNLOADED:
    case TrackerListModel::COL_MSG:
    case TrackerListModel::COL_NEXT_ANNOUNCE:
    case TrackerListModel::COL_MIN_ANNOUNCE:
        option->text.clear();
        break;
    default:
        break;
    }
}

void TrackerListItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!m_view->isCompact())
    {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    Design::paintCompactRowBackground(painter, option);
    Design::paintCompactRow(painter, option, compactRow(index, m_view->isExpanded(index)), contentRect(option));
}

QSize TrackerListItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!m_view->isCompact())
        return QStyledItemDelegate::sizeHint(option, index);

    QStyleOptionViewItem rowOption {option};
    rowOption.rect = {0, 0, (m_view->viewport()->width() - (index.parent().isValid() ? m_view->indentation() : 0)), 0};
    const int width = contentRect(rowOption).width();
    return {0, Design::compactRowHeight(compactRow(index, m_view->isExpanded(index)), width)};
}

bool TrackerListItemDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (m_view->isCompact() && (event->type() == QEvent::MouseButtonRelease) && index.model()->hasChildren(index))
    {
        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        // The status before the arrow belongs to the button, because its length changes with each announce
        const QRect iconRect = Design::compactRowIconRect(option, compactRow(index, m_view->isExpanded(index)), contentRect(option));
        if ((mouseEvent->button() == Qt::LeftButton) && iconRect.united({contentRect(option).left(), iconRect.top(), 1, iconRect.height()}).adjusted(-4, -4, 4, 4).contains(mouseEvent->position().toPoint()))
        {
            m_view->setExpanded(index, !m_view->isExpanded(index));
            return true;
        }
    }

    return QStyledItemDelegate::editorEvent(event, model, option, index);
}

bool TrackerListItemDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (!m_view->isCompact() || !index.isValid() || (event->type() != QEvent::ToolTip))
        return QStyledItemDelegate::helpEvent(event, view, option, index);

    QToolTip::showText(event->globalPos(), Design::compactRowDetails(index), view);
    return true;
}
