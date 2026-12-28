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


#include "filterlistbehavior.h"

#include <QAbstractItemView>
#include <QKeyEvent>
#include <QListView>
#include <QMouseEvent>
#include <QTreeView>

FilterListBehavior::FilterListBehavior(QAbstractItemView *view)
    : QObject(view)
    , m_view {view}
{
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);

    hideAllRow();
    connect(view->model(), &QAbstractItemModel::modelReset, this, &FilterListBehavior::hideAllRow);
    connect(view->model(), &QAbstractItemModel::rowsInserted, this, &FilterListBehavior::hideAllRow);
    connect(view->model(), &QAbstractItemModel::layoutChanged, this, &FilterListBehavior::hideAllRow);
}

bool FilterListBehavior::eventFilter(QObject *object, QEvent *event)
{
    if ((event->type() == QEvent::MouseButtonPress) && (object == m_view->viewport()))
    {
        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        const QModelIndex index = m_view->indexAt(mouseEvent->position().toPoint());
        if ((mouseEvent->button() == Qt::LeftButton) && index.isValid() && m_view->selectionModel()->isSelected(index))
            return reset();
    }
    else if ((event->type() == QEvent::KeyPress) && (object == m_view))
    {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (isAllHiddenAndCurrent())
        {
            // The focus ring is on the first visible row
            if ((key == Qt::Key_Space) || (key == Qt::Key_Return) || (key == Qt::Key_Enter) || (key == Qt::Key_Down))
            {
                m_view->setCurrentIndex(m_view->model()->index(1, 0));
                return true;
            }
        }
        else if (key == Qt::Key_Space)
        {
            return reset();
        }
    }

    return QObject::eventFilter(object, event);
}

void FilterListBehavior::hideAllRow()
{
    if (m_view->model()->rowCount() == 0)
        return;

    if (auto *listView = qobject_cast<QListView *>(m_view))
        listView->setRowHidden(0, true);
    else if (auto *treeView = qobject_cast<QTreeView *>(m_view))
        treeView->setRowHidden(0, {}, true);
}

bool FilterListBehavior::isAllHiddenAndCurrent() const
{
    const QModelIndex current = m_view->currentIndex();
    return (m_view->model()->rowCount() > 1) && (!current.isValid() || ((current.row() == 0) && !current.parent().isValid()));
}

bool FilterListBehavior::reset()
{
    const QModelIndex allIndex = m_view->model()->index(0, 0);
    if (m_view->currentIndex() == allIndex)
        return false;

    m_view->selectionModel()->setCurrentIndex(allIndex, QItemSelectionModel::ClearAndSelect);
    return true;
}
