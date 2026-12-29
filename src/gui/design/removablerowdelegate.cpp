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

#include "removablerowdelegate.h"

#include <QAbstractItemView>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QToolTip>

#include "base/global.h"
#include "designicons.h"
#include "designtokens.h"

namespace
{
    const int BUTTON_SIZE = 28;
    const int ROW_HEIGHT = 36;
}

RemovableRowDelegate::RemovableRowDelegate(QAbstractItemView *view)
    : QStyledItemDelegate(view)
    , m_view {view}
{
    view->viewport()->setMouseTracking(true);
    view->viewport()->installEventFilter(this);

    const auto *shortcut = new QShortcut(QKeySequence::Delete, view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(shortcut, &QShortcut::activated, this, [this]
    {
        if (const QModelIndexList rows = m_view->selectionModel()->selectedRows(); !rows.isEmpty())
            emit removeRequested(rows);
    });
}

void RemovableRowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QRect button = buttonRect(option, index);
    if (button.isNull())
    {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    // The row keeps its background behind the button
    QStyleOptionViewItem background = option;
    initStyleOption(&background, index);
    const QStyle *style = option.widget->style();
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &background, painter, option.widget);

    QStyleOptionViewItem content = contentOption(option, index);
    initStyleOption(&content, index);
    painter->save();
    painter->setClipRect(content.rect);
    style->drawControl(QStyle::CE_ItemViewItem, &content, painter, option.widget);
    painter->restore();

    if (button.contains(m_view->viewport()->mapFromGlobal(QCursor::pos())))
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(Design::color(Design::Token::BgNavSelected));
        painter->drawEllipse(button);
        painter->restore();
    }

    QRect icon {0, 0, Design::Size::ICON, Design::Size::ICON};
    icon.moveCenter(button.center());
    Design::paintIcon(painter, icon, u"trash"_s, Design::color(Design::Token::TextPrimary));
}

QSize RemovableRowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QSize size = QStyledItemDelegate::sizeHint(option, index);
    return {size.width(), std::max(size.height(), ROW_HEIGHT)};
}

bool RemovableRowDelegate::eventFilter(QObject *object, QEvent *event)
{
    // The viewport is the only filtered child of the view. It also sends events while the view is deleted.
    if (object->parent() == m_view)
    {
        if ((event->type() == QEvent::MouseMove) || (event->type() == QEvent::Leave))
            static_cast<QWidget *>(object)->update();
        return false;
    }

    return QStyledItemDelegate::eventFilter(object, event);
}

bool RemovableRowDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if ((event->type() == QEvent::MouseButtonPress) || (event->type() == QEvent::MouseButtonRelease)
            || (event->type() == QEvent::MouseButtonDblClick))
    {
        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if ((mouseEvent->button() == Qt::LeftButton) && buttonRect(option, index).contains(mouseEvent->position().toPoint()))
        {
            if (event->type() != QEvent::MouseButtonRelease)
            {
                m_pressedIndex = index;
            }
            else if (m_pressedIndex == index)
            {
                m_pressedIndex = QPersistentModelIndex();
                // The view is still busy with the click, so the row is removed after it
                QMetaObject::invokeMethod(this, [this, row = QPersistentModelIndex(index)]
                {
                    if (row.isValid())
                        emit removeRequested({row});
                }, Qt::QueuedConnection);
            }
            return true;
        }
    }

    return QStyledItemDelegate::editorEvent(event, model, option, index);
}

bool RemovableRowDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if ((event->type() == QEvent::ToolTip) && buttonRect(option, index).contains(event->pos()))
    {
        QToolTip::showText(event->globalPos(), tr("Delete"), view);
        return true;
    }

    return QStyledItemDelegate::helpEvent(event, view, option, index);
}

void RemovableRowDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyledItemDelegate::updateEditorGeometry(editor, contentOption(option, index), index);
}

QRect RemovableRowDelegate::buttonRect(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!index.isValid() || (index.column() != (index.model()->columnCount(index.parent()) - 1)))
        return {};

    const QRect rect = option.rect;
    return QStyle::visualRect(option.direction, rect
            , {(rect.right() - BUTTON_SIZE - 3), (rect.top() + ((rect.height() - BUTTON_SIZE) / 2)), BUTTON_SIZE, BUTTON_SIZE});
}

QStyleOptionViewItem RemovableRowDelegate::contentOption(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem result = option;
    if (!buttonRect(option, index).isNull())
    {
        const QRect rect = option.rect;
        result.rect = QStyle::visualRect(option.direction, rect, rect.adjusted(0, 0, -(BUTTON_SIZE + 6), 0));
    }
    return result;
}
