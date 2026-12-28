/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Roviicc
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


#include "sidebaritemdelegate.h"

#include <QPainter>
#include <QRegularExpression>
#include <QTreeView>

#include "base/global.h"
#include "designicons.h"
#include "designstyle.h"
#include "designtokens.h"

using Design::Token;

namespace
{
    const int PADDING = 8;
    const int SPACING = 8;
    const int ROW_GAP = 2;

    // The hidden first row "All" can be the current one. Then the row after it shows the keyboard focus.
    bool standsForHiddenRow(const QStyleOptionViewItem &option, const QModelIndex &index)
    {
        if ((index.row() != 1) || index.parent().isValid())
            return false;

        const auto *view = qobject_cast<const QTreeView *>(option.widget);
        if (!view || !view->hasFocus() || !view->isRowHidden(0, {}))
            return false;

        const QModelIndex current = view->currentIndex();
        return !current.isValid() || ((current.row() == 0) && !current.parent().isValid());
    }
}

QSize SidebarItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(Design::Size::CONTROL, (option.fontMetrics.height() + 8)) + ROW_GAP);
    return size;
}

void SidebarItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
    const bool focused = option.state.testFlag(QStyle::State_KeyboardFocusChange)
            && (option.state.testFlag(QStyle::State_HasFocus) || standsForHiddenRow(option, index));
    const QRect rowRect = option.rect.adjusted(0, (ROW_GAP / 2), 0, -(ROW_GAP / 2));
    if (const QVariant count = index.data(CountRole); count.isValid())
    {
        paintRow(painter, rowRect, index.data(Qt::DecorationRole).value<QIcon>(), index.data(Qt::DisplayRole).toString()
                , (((count.typeId() == QMetaType::QString) || (count.toInt() > 0)) ? count.toString() : QString())
                , option.state.testFlag(QStyle::State_Selected), hovered, focused, option.direction);
        return;
    }

    // The other models give the text as "Name (count)"
    static const QRegularExpression countPattern {uR"(^(.*\S)\s*\((\d+)\)$)"_s, QRegularExpression::DotMatchesEverythingOption};
    const QString text = index.data(Qt::DisplayRole).toString();
    const QRegularExpressionMatch match = countPattern.match(text);

    // The first row means "All": no filter is active, so it is not highlighted
    const bool isAllRow = (index.row() == 0) && !index.parent().isValid();
    const bool selected = option.state.testFlag(QStyle::State_Selected) && !isAllRow;

    paintRow(painter, rowRect, Design::neutralIcon(index.data(Qt::DecorationRole).value<QIcon>())
            , (match.hasMatch() ? match.captured(1) : text), (match.hasMatch() ? match.captured(2) : QString())
            , selected, hovered, focused, option.direction);
}

void SidebarItemDelegate::paintRow(QPainter *painter, const QRect &rect, const QIcon &icon, const QString &text, const QString &count
        , const bool isSelected, const bool isHovered, const bool hasFocusRing, const Qt::LayoutDirection direction)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    if (isSelected || isHovered)
    {
        painter->setPen(Qt::NoPen);
        painter->setBrush(Design::color(isSelected ? Token::BgNavSelected : Token::BgRaised));
        painter->drawRoundedRect(rect, Design::Size::RADIUS_CONTROL, Design::Size::RADIUS_CONTROL);
    }
    if (hasFocusRing)
        DesignStyle::drawFocusRing(painter, QRectF(rect).adjusted(1, 1, -1, -1), Design::Size::RADIUS_CONTROL);

    const QRect content = rect.adjusted(PADDING, 0, -PADDING, 0);
    const auto place = [&content, direction](const QRect &logicalRect) { return QStyle::visualRect(direction, content, logicalRect); };

    const QRect iconRect {content.left(), (content.center().y() - (Design::Size::ICON / 2) + 1), Design::Size::ICON, Design::Size::ICON};
    icon.paint(painter, place(iconRect));

    int right = content.right();
    if (!count.isEmpty())
    {
        painter->setFont(Design::font(Design::TextStyle::Caption));
        painter->setPen(Design::color(Token::TextSecondary));
        const int countWidth = painter->fontMetrics().horizontalAdvance(count);
        painter->drawText(place({(right - countWidth), content.top(), (countWidth + 1), content.height()}), Qt::AlignCenter, count);
        right -= countWidth + SPACING;
    }

    const int textLeft = iconRect.right() + 1 + SPACING;
    const QRect textRect {textLeft, content.top(), qMax(0, (right - textLeft)), content.height()};
    painter->setFont(Design::font(Design::TextStyle::BodyMedium));
    painter->setPen(Design::color(Token::TextPrimary));
    const QString elidedText = painter->fontMetrics().elidedText(text, Qt::ElideRight, textRect.width());
    painter->drawText(place(textRect), static_cast<int>(QStyle::visualAlignment(direction, Qt::AlignLeft) | Qt::AlignVCenter), elidedText);

    painter->restore();
}
