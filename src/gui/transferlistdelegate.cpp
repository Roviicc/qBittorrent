/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include "transferlistdelegate.h"

#include <QHeaderView>
#include <QModelIndex>
#include <QPainter>
#include <QTextLayout>
#include <QTreeView>

#include "base/bittorrent/torrent.h"
#include "base/preferences.h"
#include "design/designstyle.h"
#include "design/designtokens.h"
#include "transferlistmodel.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int CELL_PADDING = 6;
    const int PROGRESS_WIDTH = 40;
    const int PROGRESS_HEIGHT = 4;
    const int PERCENT_WIDTH = 44;
    const int STATUS_SPACING = 8;

    int textFlags(const Qt::LayoutDirection direction, const Qt::Alignment alignment)
    {
        return static_cast<int>(QStyle::visualAlignment(direction, alignment) | Qt::AlignVCenter) | Qt::TextSingleLine;
    }
}

TransferListDelegate::TransferListDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

int TransferListDelegate::firstVisibleColumn(const QHeaderView *header)
{
    for (int visualIndex = 0; visualIndex < header->count(); ++visualIndex)
    {
        const int logicalIndex = header->logicalIndex(visualIndex);
        if (!header->isSectionHidden(logicalIndex))
            return logicalIndex;
    }
    return -1;
}

QRect TransferListDelegate::checkBoxRect(const QRect &cellRect, const Qt::LayoutDirection direction)
{
    const int size = Design::Size::ICON;
    const QRect rect {(cellRect.left() + CHECKBOX_MARGIN), (cellRect.top() + ((cellRect.height() - size) / 2)), size, size};
    return QStyle::visualRect(direction, cellRect, rect);
}

bool TransferListDelegate::isCompact() const
{
    return m_isCompact;
}

void TransferListDelegate::setCompact(const bool value)
{
    m_isCompact = value;
}

QSize TransferListDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);

    switch (index.column())
    {
    case TransferListModel::TR_PROGRESS:
        size.setWidth(PROGRESS_WIDTH + PERCENT_WIDTH + (2 * CELL_PADDING));
        break;
    case TransferListModel::TR_STATUS:
    {
        const QFontMetrics titleMetrics {Design::font(TextStyle::BodyMedium)};
        const QFontMetrics reasonMetrics {Design::font(TextStyle::Caption)};
        const QString reason = index.data(TransferListModel::StatusReasonRole).toString();
        const int textWidth = qMax(titleMetrics.horizontalAdvance(index.data().toString())
                , (m_isCompact ? 0 : reasonMetrics.horizontalAdvance(reason)));
        size.setWidth(Design::Size::ICON + STATUS_SPACING + textWidth + (2 * CELL_PADDING) + 2);
        break;
    }
    default:
        size.rwidth() += 2 * CELL_PADDING;
        break;
    }

    if (const auto *view = qobject_cast<const QTreeView *>(option.widget); view && (firstVisibleColumn(view->header()) == index.column()))
        size.rwidth() += CHECKBOX_COLUMN_WIDTH;

    // Two lines of text must fit, also with a large system font
    const int lineHeight = QFontMetrics(Design::font(TextStyle::Body)).height();
    size.setHeight(m_isCompact ? qMax(Design::Size::ROW_COMPACT, (lineHeight + 8)) : qMax(Design::Size::ROW, ((2 * lineHeight) + 4)));
    return size;
}

void TransferListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // Background of the cell: hover and selection
    QStyleOptionViewItem cellOption {option};
    initStyleOption(&cellOption, index);
    const QWidget *widget = option.widget;
    widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &cellOption, painter, widget);

    const auto position = cellOption.viewItemPosition;
    const bool isFirst = (position == QStyleOptionViewItem::Beginning) || (position == QStyleOptionViewItem::OnlyOne);
    const bool isLast = (position == QStyleOptionViewItem::End) || (position == QStyleOptionViewItem::OnlyOne);
    if (isFirst)
    {
        DesignStyle::drawCheckIndicator(painter, checkBoxRect(option.rect, option.direction)
                , (option.state.testFlag(QStyle::State_Selected) ? Qt::Checked : Qt::Unchecked), true);
    }

    const QRect rect = QStyle::visualRect(option.direction, option.rect
            , option.rect.adjusted((CELL_PADDING + (isFirst ? CHECKBOX_COLUMN_WIDTH : 0)), 0, -(CELL_PADDING + (isLast ? CELL_PADDING : 0)), 0));
    if (rect.width() <= 0)
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setClipRect(option.rect, Qt::IntersectClip);

    switch (index.column())
    {
    case TransferListModel::TR_NAME:
        paintName(painter, option, index, rect);
        break;
    case TransferListModel::TR_PROGRESS:
        paintProgress(painter, option, index, rect);
        break;
    case TransferListModel::TR_STATUS:
        paintStatus(painter, option, index, rect);
        break;
    default:
    {
        painter->setFont(Design::font(TextStyle::Body));
        painter->setPen(Design::color(Token::TextPrimary));
        const QVariant alignment = index.data(Qt::TextAlignmentRole);
        const Qt::Alignment align = alignment.isValid() ? static_cast<Qt::Alignment>(alignment.toInt()) : Qt::AlignLeft;
        const QString text = painter->fontMetrics().elidedText(index.data().toString(), Qt::ElideRight, rect.width());
        painter->drawText(rect, textFlags(option.direction, (align & Qt::AlignHorizontal_Mask)), text);
        break;
    }
    }

    painter->restore();
}

void TransferListDelegate::paintName(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index, const QRect &rect) const
{
    const QString name = index.data().toString();
    if (!m_isCompact)
    {
        painter->setPen(Design::color(Token::TextPrimary));
        paintWrappedName(painter, rect, name, option.direction);
        return;
    }

    painter->setFont(Design::font(TextStyle::BodyMedium));
    painter->setPen(Design::color(Token::TextPrimary));
    painter->drawText(rect, textFlags(option.direction, Qt::AlignLeft)
            , painter->fontMetrics().elidedText(name.simplified(), Qt::ElideRight, rect.width()));
}

void TransferListDelegate::paintWrappedName(QPainter *painter, const QRect &rect, const QString &text, const Qt::LayoutDirection direction)
{
    const QFont font = Design::font(TextStyle::BodyMedium);
    const QFontMetrics metrics {font};
    painter->setFont(font);

    // Line breaks in a name would hide the rest of it
    const QString name = text.simplified();
    const int flags = textFlags(direction, Qt::AlignLeft);

    if (metrics.horizontalAdvance(name) <= rect.width())
    {
        painter->drawText(rect, flags, metrics.elidedText(name, Qt::ElideRight, rect.width()));
        return;
    }

    QTextLayout layout {name, font};
    QTextOption textOption;
    textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(textOption);
    layout.beginLayout();
    QTextLine firstLine = layout.createLine();
    firstLine.setLineWidth(rect.width());
    const int firstLength = firstLine.textLength();
    layout.endLayout();

    const int lineHeight = metrics.height();
    const int top = rect.center().y() - lineHeight + 1;
    painter->drawText(QRect(rect.left(), top, rect.width(), lineHeight), flags, name.left(firstLength).trimmed());
    painter->drawText(QRect(rect.left(), (top + lineHeight), rect.width(), lineHeight), flags
            , metrics.elidedText(name.mid(firstLength), Qt::ElideRight, rect.width()));
}

void TransferListDelegate::paintProgress(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index, const QRect &rect) const
{
    const qreal progress = index.data(TransferListModel::UnderlyingDataRole).toReal();
    const QColor stateColor = Preferences::instance()->getProgressBarFollowsTextColor()
            ? index.data(Qt::ForegroundRole).value<QColor>() : QColor();

    const QRect barRect {rect.left(), (rect.center().y() - (PROGRESS_HEIGHT / 2) + 1), qMin(PROGRESS_WIDTH, rect.width()), PROGRESS_HEIGHT};
    painter->save();
    if (option.direction == Qt::RightToLeft)
    {
        // The bar fills from the right
        painter->translate((2 * rect.left()) + rect.width(), 0);
        painter->scale(-1, 1);
    }
    DesignStyle::drawProgress(painter, barRect, (progress / 100), (stateColor.isValid() ? stateColor : Design::color(Token::ProgressFill)));
    painter->restore();

    const QRect textRect = QStyle::visualRect(option.direction, rect, rect.adjusted((PROGRESS_WIDTH + 4), 0, 0, 0));
    painter->setFont(Design::font(TextStyle::Body));
    painter->setPen(Design::color(Token::TextPrimary));
    // Rounded down, so 100% means that nothing is missing. The details show the exact value.
    painter->drawText(textRect, textFlags(option.direction, Qt::AlignRight), (QString::number(static_cast<int>(progress)) + u'%'));
}

void TransferListDelegate::paintStatus(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index, const QRect &rect) const
{
    const QVariant foreground = index.data(Qt::ForegroundRole);
    const QColor color = foreground.isValid() ? foreground.value<QColor>() : Design::color(Token::TextPrimary);
    const auto place = [&option, &rect](const QRect &logicalRect) { return QStyle::visualRect(option.direction, rect, logicalRect); };

    const QRect iconRect {rect.left(), (rect.center().y() - (Design::Size::ICON / 2) + 1), Design::Size::ICON, Design::Size::ICON};
    index.siblingAtColumn(TransferListModel::TR_NAME).data(Qt::DecorationRole).value<QIcon>().paint(painter, place(iconRect));

    QRect textRect = rect.adjusted((Design::Size::ICON + STATUS_SPACING), 0, 0, 0);
    if (textRect.width() <= 0)
        return;

    const int flags = textFlags(option.direction, Qt::AlignLeft);
    const QFontMetrics titleMetrics {Design::font(TextStyle::BodyMedium)};
    const QString title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, textRect.width());
    const QString reason = m_isCompact ? QString() : index.data(TransferListModel::StatusReasonRole).toString();

    if (!reason.isEmpty())
    {
        const QFontMetrics reasonMetrics {Design::font(TextStyle::Caption)};
        const int height = titleMetrics.height() + reasonMetrics.height();
        const int top = rect.center().y() - (height / 2) + 1;
        const QRect reasonRect {textRect.left(), (top + titleMetrics.height()), textRect.width(), reasonMetrics.height()};
        painter->setFont(Design::font(TextStyle::Caption));
        painter->setPen(Design::color(Token::TextSecondary));
        painter->drawText(place(reasonRect), flags, reasonMetrics.elidedText(reason, Qt::ElideRight, reasonRect.width()));
        textRect = {textRect.left(), top, textRect.width(), titleMetrics.height()};
    }

    painter->setFont(Design::font(TextStyle::BodyMedium));
    painter->setPen(color);
    painter->drawText(place(textRect), flags, title);
}
