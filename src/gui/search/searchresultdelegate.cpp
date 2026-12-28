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

#include "searchresultdelegate.h"

#include <QAbstractItemView>
#include <QItemSelectionModel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QStyleOptionButton>

#include "base/global.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/transferlistdelegate.h"
#include "searchsortmodel.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int CELL_PADDING = 8;
    const int BUTTON_MARGIN = 12;
    const int ERROR_ICON_SIZE = 12;

    bool isDownloading(const QModelIndex &index)
    {
        return index.siblingAtColumn(SearchSortModel::NAME).data(SearchSortModel::DownloadingRole).toBool();
    }

    QString errorText(const QModelIndex &index)
    {
        return index.siblingAtColumn(SearchSortModel::NAME).data(SearchSortModel::ErrorRole).toString();
    }

    // One main button: it belongs to the row that is selected alone
    bool isMainRow(const QStyleOptionViewItem &option)
    {
        const auto *view = qobject_cast<const QAbstractItemView *>(option.widget);
        return option.state.testFlag(QStyle::State_Selected) && view && (view->selectionModel()->selectedRows().size() == 1);
    }

    QString buttonText(const QModelIndex &index)
    {
        return errorText(index).isEmpty() ? SearchResultDelegate::tr("Download") : SearchResultDelegate::tr("Try again");
    }
}

SearchResultDelegate::SearchResultDelegate(QWidget *parent)
    : QStyledItemDelegate(parent)
    , m_button {new QPushButton(parent)}
    , m_primaryButton {new QPushButton(parent)}
{
    m_primaryButton->setProperty("kind", u"primary"_s);
    for (QPushButton *button : {m_button, m_primaryButton})
    {
        button->setFocusPolicy(Qt::NoFocus);
        button->hide();
    }
}

int SearchResultDelegate::buttonColumnWidth() const
{
    m_primaryButton->setText(tr("Download"));
    m_primaryButton->setIcon(Design::icon(u"download"_s, Token::TextOnFill));
    m_button->setText(tr("Try again"));
    return qMax(m_primaryButton->sizeHint().width(), m_button->sizeHint().width()) + CELL_PADDING + BUTTON_MARGIN;
}

QSize SearchResultDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    if (index.column() == SearchSortModel::ACTION)
        size.setWidth(buttonColumnWidth());
    else
        size.rwidth() += 2 * CELL_PADDING;

    // Two lines of text must fit, also with a large system font
    const int lineHeight = QFontMetrics(Design::font(TextStyle::Body)).height();
    size.setHeight(qMax(Design::Size::ROW, ((2 * lineHeight) + 4)));
    return size;
}

void SearchResultDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // Background of the cell: hover and selection
    QStyleOptionViewItem cellOption {option};
    initStyleOption(&cellOption, index);
    option.widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &cellOption, painter, option.widget);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setClipRect(option.rect, Qt::IntersectClip);

    const bool isVisited = index.siblingAtColumn(SearchSortModel::NAME).data(SearchSortModel::VisitedRole).toBool();
    painter->setPen(Design::color(isVisited ? Token::TextSecondary : Token::TextPrimary));

    const QRect rect = option.rect.adjusted(CELL_PADDING, 0, -CELL_PADDING, 0);

    switch (index.column())
    {
    case SearchSortModel::ACTION:
        paintButton(painter, option, index);
        break;
    case SearchSortModel::NAME:
        paintName(painter, option, index, rect);
        break;
    default:
    {
        painter->setFont(Design::font(TextStyle::Body));
        const Qt::Alignment alignment = static_cast<Qt::Alignment>(index.data(Qt::TextAlignmentRole).toInt()) & Qt::AlignHorizontal_Mask;
        const Qt::Alignment visualAlignment = QStyle::visualAlignment(option.direction, (alignment ? alignment : Qt::AlignLeft));
        painter->drawText(rect, static_cast<int>(visualAlignment | Qt::AlignVCenter)
                , painter->fontMetrics().elidedText(index.data().toString(), Qt::ElideRight, rect.width()));
        break;
    }
    }

    painter->restore();
}

void SearchResultDelegate::paintName(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index, const QRect &rect) const
{
    if (rect.width() <= 0)
        return;

    const QString name = index.data().toString();
    const QString error = errorText(index);
    if (error.isEmpty())
    {
        TransferListDelegate::paintWrappedName(painter, rect, name, option.direction);
        return;
    }

    const int flags = static_cast<int>(QStyle::visualAlignment(option.direction, Qt::AlignLeft) | Qt::AlignVCenter) | Qt::TextSingleLine;
    const QFontMetrics nameMetrics {Design::font(TextStyle::BodyMedium)};
    const QFontMetrics errorMetrics {Design::font(TextStyle::Caption)};
    const int top = rect.center().y() - ((nameMetrics.height() + errorMetrics.height()) / 2) + 1;
    painter->setFont(Design::font(TextStyle::BodyMedium));
    painter->drawText(QRect(rect.left(), top, rect.width(), nameMetrics.height()), flags
            , nameMetrics.elidedText(name.simplified(), Qt::ElideRight, rect.width()));

    const QRect errorRect {rect.left(), (top + nameMetrics.height()), rect.width(), errorMetrics.height()};
    const QRect iconRect {errorRect.left(), (errorRect.center().y() - (ERROR_ICON_SIZE / 2) + 1), ERROR_ICON_SIZE, ERROR_ICON_SIZE};
    const QRect textRect = errorRect.adjusted((ERROR_ICON_SIZE + 4), 0, 0, 0);
    const QColor color = Design::color(Token::StatusError);
    Design::paintIcon(painter, QStyle::visualRect(option.direction, errorRect, iconRect), u"error-circle"_s, color);
    painter->setFont(Design::font(TextStyle::Caption));
    painter->setPen(color);
    painter->drawText(QStyle::visualRect(option.direction, errorRect, textRect), flags
            , errorMetrics.elidedText(error.simplified(), Qt::ElideRight, textRect.width()));
}

void SearchResultDelegate::paintButton(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto *view = qobject_cast<const QAbstractItemView *>(option.widget);
    if (!view)
        return;

    const bool isPrimary = isMainRow(option);
    const QPushButton *button = isPrimary ? m_primaryButton : m_button;
    const QRect rect = buttonRect(option, index);

    QStyleOptionButton buttonOption;
    buttonOption.initFrom(button);
    buttonOption.direction = option.direction;
    buttonOption.rect = rect;
    buttonOption.text = buttonText(index);
    buttonOption.icon = button->icon();
    buttonOption.iconSize = QSize(Design::Size::ICON, Design::Size::ICON);
    buttonOption.state = QStyle::State_Raised;
    if (!isDownloading(index))
    {
        buttonOption.state |= QStyle::State_Enabled;
        const QPoint cursorPosition = view->viewport()->mapFromGlobal(QCursor::pos());
        if (option.state.testFlag(QStyle::State_MouseOver) && buttonOption.rect.contains(cursorPosition))
            buttonOption.state |= (m_pressedIndex == index) ? (QStyle::State_MouseOver | QStyle::State_Sunken) : QStyle::State_MouseOver;
    }
    button->style()->drawControl(QStyle::CE_PushButton, &buttonOption, painter, button);
}

QRect SearchResultDelegate::buttonRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QPushButton *button = isMainRow(option) ? m_primaryButton : m_button;
    const bool hasIcon = (button == m_primaryButton) && errorText(index).isEmpty();
    button->setText(buttonText(index));
    button->setIcon(hasIcon ? Design::icon(u"download"_s, Token::TextOnFill) : QIcon());
    const int width = button->sizeHint().width();
    const QRect rect {(option.rect.right() - BUTTON_MARGIN - width + 1), (option.rect.center().y() - (Design::Size::CONTROL / 2) + 1)
            , width, Design::Size::CONTROL};
    return QStyle::visualRect(option.direction, option.rect, rect);
}

bool SearchResultDelegate::editorEvent(QEvent *event, [[maybe_unused]] QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (index.column() != SearchSortModel::ACTION)
        return false;

    auto *view = qobject_cast<QAbstractItemView *>(const_cast<QWidget *>(option.widget));
    switch (event->type())
    {
    case QEvent::MouseMove:
        // The button is highlighted under the mouse
        if (view)
            view->update(index);
        return false;

    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    {
        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        const bool isOnButton = (mouseEvent->button() == Qt::LeftButton) && !isDownloading(index)
                && buttonRect(option, index).contains(mouseEvent->position().toPoint());
        const bool isClicked = (event->type() == QEvent::MouseButtonRelease) && isOnButton && (m_pressedIndex == index);
        m_pressedIndex = ((event->type() == QEvent::MouseButtonPress) && isOnButton) ? QPersistentModelIndex(index) : QPersistentModelIndex();
        if (view)
            view->update(index);
        if (isClicked)
            emit downloadRequested(index);
        return false;
    }

    default:
        return false;
    }
}
