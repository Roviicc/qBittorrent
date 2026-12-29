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


#include "compactrow.h"

#include <QAbstractItemModel>
#include <QFontMetrics>
#include <QHeaderView>
#include <QModelIndex>
#include <QPainter>
#include <QStyleOptionViewItem>
#include <QTextLayout>
#include <QTreeView>

#include "base/global.h"
#include "designicons.h"

namespace
{
    const int VERTICAL_PADDING = 8;
    const int TITLE_LINE_HEIGHT = 20;
    const int LINE_HEIGHT = 18;
    const int SIDE_SPACING = 12;
    const int SEPARATOR_HEIGHT = 1;

    int titleLineHeight(const QFontMetrics &metrics)
    {
        return qMax(TITLE_LINE_HEIGHT, metrics.height());
    }

    int captionLineHeight(const QFontMetrics &metrics)
    {
        return qMax(LINE_HEIGHT, metrics.height());
    }

    int sideWidth(const Design::CompactRow &row, const QFontMetrics &metrics)
    {
        int width = 0;
        for (const QString &line : row.sideLines)
            width = qMax(width, metrics.horizontalAdvance(line));
        return width;
    }

    QStringList titleLines(const Design::CompactRow &row, const QFont &font, const int width)
    {
        const QFontMetrics metrics {font};
        // Line breaks in a name would hide the rest of it
        const QString title = row.title.simplified();
        if (!row.isTitleWrapped || (width <= 0) || (metrics.horizontalAdvance(title) <= width))
            return {metrics.elidedText(title, Qt::ElideMiddle, width)};

        QStringList result;
        QTextLayout layout {title, font};
        QTextOption textOption;
        textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(textOption);
        layout.beginLayout();
        for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine())
        {
            line.setLineWidth(width);
            result.append(title.mid(line.textStart(), line.textLength()).trimmed());
        }
        layout.endLayout();
        return result;
    }

    int titleWidth(const Design::CompactRow &row, const QFontMetrics &sideMetrics, const int width)
    {
        const int side = sideWidth(row, sideMetrics);
        return qMax(0, (width - ((side > 0) ? (side + SIDE_SPACING) : 0)));
    }
}

int Design::compactRowHeight(const CompactRow &row, const int width)
{
    const QFont titleFont = font(row.titleStyle);
    const QFontMetrics titleMetrics {titleFont};
    const QFontMetrics captionMetrics {font(TextStyle::Caption)};

    const int titleHeight = titleLines(row, titleFont, titleWidth(row, captionMetrics, width)).size() * titleLineHeight(titleMetrics);
    const int mainHeight = titleHeight + (row.lines.size() * captionLineHeight(captionMetrics));
    const int sideHeight = row.sideLines.size() * captionLineHeight(captionMetrics);
    return qMax(mainHeight, sideHeight) + (2 * VERTICAL_PADDING) + SEPARATOR_HEIGHT;
}

void Design::paintCompactRow(QPainter *painter, const QStyleOptionViewItem &option, const CompactRow &row, const QRect &rect)
{
    if (rect.width() <= 0)
        return;

    const auto place = [&option, &rect](const QRect &logicalRect) { return QStyle::visualRect(option.direction, rect, logicalRect); };
    const int startFlags = static_cast<int>(QStyle::visualAlignment(option.direction, Qt::AlignLeft) | Qt::AlignVCenter) | Qt::TextSingleLine;
    const int endFlags = static_cast<int>(QStyle::visualAlignment(option.direction, Qt::AlignRight) | Qt::AlignVCenter) | Qt::TextSingleLine;

    const QFont titleFont = font(row.titleStyle);
    const QFont captionFont = font(TextStyle::Caption);
    const QFontMetrics captionMetrics {captionFont};
    const int width = titleWidth(row, captionMetrics, rect.width());
    const int captionHeight = captionLineHeight(captionMetrics);
    const int titleHeight = titleLineHeight(QFontMetrics(titleFont));

    painter->save();

    int top = rect.top() + VERTICAL_PADDING;
    painter->setFont(titleFont);
    painter->setPen(color(Token::TextPrimary));
    for (const QString &line : asConst(titleLines(row, titleFont, width)))
    {
        painter->drawText(place({rect.left(), top, width, titleHeight}), startFlags, line);
        top += titleHeight;
    }

    painter->setFont(captionFont);
    for (const CompactRow::Line &line : row.lines)
    {
        painter->setPen(color(line.token));
        painter->drawText(place({rect.left(), top, width, captionHeight}), startFlags
                , captionMetrics.elidedText(line.text, Qt::ElideRight, width));
        top += captionHeight;
    }

    top = rect.top() + VERTICAL_PADDING;
    painter->setPen(color(Token::TextSecondary));
    for (const QString &line : row.sideLines)
    {
        painter->drawText(place({rect.left(), top, rect.width(), captionHeight}), endFlags, line);
        top += captionHeight;
    }

    painter->restore();

    if (const QRect iconRect = compactRowIconRect(option, row, rect); iconRect.isValid())
        paintIcon(painter, iconRect, row.lineIcon, color(Token::TextSecondary));
}

QRect Design::compactRowIconRect(const QStyleOptionViewItem &option, const CompactRow &row, const QRect &rect)
{
    if (row.lineIcon.isEmpty() || row.lines.isEmpty())
        return {};

    const QFont titleFont = font(row.titleStyle);
    const QFontMetrics captionMetrics {font(TextStyle::Caption)};
    const int width = titleWidth(row, captionMetrics, rect.width());
    const int titleHeight = titleLines(row, titleFont, width).size() * titleLineHeight(QFontMetrics(titleFont));
    const int textWidth = qMin(captionMetrics.horizontalAdvance(row.lines.first().text), qMax(0, (width - Size::ICON - 4)));
    const int top = rect.top() + VERTICAL_PADDING + titleHeight + ((captionLineHeight(captionMetrics) - Size::ICON) / 2);
    return QStyle::visualRect(option.direction, rect, {(rect.left() + textWidth + 4), top, Size::ICON, Size::ICON});
}

void Design::paintCompactRowBackground(QPainter *painter, const QStyleOptionViewItem &option)
{
    const QRect separatorRect {option.rect.left(), option.rect.bottom(), option.rect.width(), SEPARATOR_HEIGHT};
    painter->fillRect(separatorRect, color(Token::BorderDefault));

    const bool isSelected = option.state.testFlag(QStyle::State_Selected);
    if (!isSelected && !option.state.testFlag(QStyle::State_MouseOver))
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color(isSelected ? Token::BgSelected : Token::BgHover));
    painter->drawRoundedRect(option.rect.adjusted(0, 0, 0, -SEPARATOR_HEIGHT), Size::RADIUS_CONTROL, Size::RADIUS_CONTROL);
    painter->restore();
}

QString Design::compactRowDetails(const QModelIndex &index)
{
    const QAbstractItemModel *model = index.model();
    if (!model)
        return {};

    QStringList details;
    for (int column = 0; column < model->columnCount(index.parent()); ++column)
    {
        // Columns without a name are not meant to be seen
        const QVariant header = model->headerData(column, Qt::Horizontal);
        const QString name = (header.typeId() == QMetaType::QString) ? header.toString() : QString();
        const QString value = index.siblingAtColumn(column).data().toString();
        if (!name.isEmpty() && !value.isEmpty())
            details.append(name.toHtmlEscaped() + u": " + value.toHtmlEscaped());
    }
    return u"<p style='white-space:pre-wrap'>" + details.join(u"<br>") + u"</p>";
}

Design::CompactListMode::CompactListMode(QTreeView *view)
    : m_view {view}
{
}

bool Design::CompactListMode::isEnabled() const
{
    return (m_column >= 0);
}

void Design::CompactListMode::setEnabled(const bool value, const int column)
{
    if (value == isEnabled())
        return;

    QHeaderView *header = m_view->header();
    if (value)
    {
        m_tableState = header->saveState();
        m_isRootDecorated = m_view->rootIsDecorated();
        m_column = column;
        for (int i = 0; i < header->count(); ++i)
            header->setSectionHidden(i, (i != column));
        header->setSectionResizeMode(column, QHeaderView::Stretch);
        header->hide();
        m_view->setRootIsDecorated(false);
        m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    else
    {
        header->setSectionResizeMode(m_column, QHeaderView::Interactive);
        header->restoreState(m_tableState);
        header->show();
        m_view->setRootIsDecorated(m_isRootDecorated);
        m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        // Reset last, so everything that was stored before is still the state of the table
        m_column = -1;
    }
    m_view->doItemsLayout();
}

QByteArray Design::CompactListMode::tableState() const
{
    return isEnabled() ? m_tableState : m_view->header()->saveState();
}

void Design::CompactListMode::restoreTableState(const QByteArray &state)
{
    const int column = m_column;
    const bool wasEnabled = isEnabled();
    setEnabled(false, column);
    m_view->header()->restoreState(state);
    setEnabled(wasEnabled, column);
}
