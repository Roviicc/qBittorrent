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


#include "transferlistheader.h"

#include <QItemSelectionModel>
#include <QMouseEvent>
#include <QPainter>
#include <QTreeView>

#include "design/designstyle.h"
#include "transferlistdelegate.h"

TransferListHeader::TransferListHeader(QTreeView *view)
    : QHeaderView(Qt::Horizontal, view)
    , m_view {view}
{
    setSectionsMovable(true);
    setSectionsClickable(true);
    setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
}

void TransferListHeader::updateCheckState()
{
    const qsizetype rowCount = m_view->model() ? m_view->model()->rowCount() : 0;
    const qsizetype selectedCount = m_view->selectionModel() ? m_view->selectionModel()->selectedRows().size() : 0;
    const Qt::CheckState state = (selectedCount == 0) ? Qt::Unchecked : ((selectedCount >= rowCount) ? Qt::Checked : Qt::PartiallyChecked);
    if (state == m_checkState)
        return;

    m_checkState = state;
    viewport()->update();
}

QRect TransferListHeader::checkBoxRect() const
{
    const int column = TransferListDelegate::firstVisibleColumn(this);
    if (column < 0)
        return {};

    const QRect sectionRect {sectionViewportPosition(column), 0, sectionSize(column), viewport()->height()};
    return TransferListDelegate::checkBoxRect(sectionRect, layoutDirection());
}

void TransferListHeader::mousePressEvent(QMouseEvent *event)
{
    if ((event->button() == Qt::LeftButton) && checkBoxRect().adjusted(-6, -6, 6, 6).contains(event->position().toPoint()))
    {
        m_isCheckBoxPressed = true;
        if (m_checkState == Qt::Checked)
            m_view->clearSelection();
        else
            m_view->selectAll();
        return;
    }

    QHeaderView::mousePressEvent(event);
}

void TransferListHeader::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_isCheckBoxPressed)
    {
        m_isCheckBoxPressed = false;
        return;
    }

    QHeaderView::mouseReleaseEvent(event);
}

void TransferListHeader::paintSection(QPainter *painter, const QRect &rect, const int logicalIndex) const
{
    if (logicalIndex != TransferListDelegate::firstVisibleColumn(this))
    {
        QHeaderView::paintSection(painter, rect, logicalIndex);
        return;
    }

    painter->fillRect(rect, palette().color(QPalette::Base));
    const int offset = TransferListDelegate::CHECKBOX_COLUMN_WIDTH;
    const QRect labelRect = isRightToLeft() ? rect.adjusted(0, 0, -offset, 0) : rect.adjusted(offset, 0, 0, 0);
    QHeaderView::paintSection(painter, labelRect, logicalIndex);
    DesignStyle::drawCheckIndicator(painter, TransferListDelegate::checkBoxRect(rect, layoutDirection()), m_checkState, isEnabled());
}
