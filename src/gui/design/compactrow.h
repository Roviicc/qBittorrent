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


#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include "designtokens.h"

class QModelIndex;
class QPainter;
class QRect;
class QStyleOptionViewItem;
class QTreeView;

namespace Design
{
    // One row of a list in a narrow panel. It shows the values that a table spreads over many columns.
    struct CompactRow
    {
        struct Line
        {
            QString text {};
            Token token = Token::TextSecondary;
        };

        QString title {};
        TextStyle titleStyle = TextStyle::BodyMedium;
        bool isTitleWrapped = false;
        QList<Line> lines {};
        QStringList sideLines {};
        // Shown after the first of `lines`, for example an arrow that opens the row
        QString lineIcon {};
    };

    int compactRowHeight(const CompactRow &row, int width);
    // `rect` is the area of the text, without the space for icons and buttons
    void paintCompactRow(QPainter *painter, const QStyleOptionViewItem &option, const CompactRow &row, const QRect &rect);
    QRect compactRowIconRect(const QStyleOptionViewItem &option, const CompactRow &row, const QRect &rect);
    // Background of the selection and the line under the row
    void paintCompactRowBackground(QPainter *painter, const QStyleOptionViewItem &option);

    // All values of the row, for the tooltip
    QString compactRowDetails(const QModelIndex &index);

    // Switches a table to a list with one column and back. It keeps the state of the table.
    class CompactListMode final
    {
        Q_DISABLE_COPY_MOVE(CompactListMode)

    public:
        explicit CompactListMode(QTreeView *view);

        bool isEnabled() const;
        void setEnabled(bool value, int column);

        // The state to store: always the state of the table
        QByteArray tableState() const;
        void restoreTableState(const QByteArray &state);

    private:
        QTreeView *m_view = nullptr;
        QByteArray m_tableState;
        int m_column = -1;
        bool m_isRootDecorated = true;
    };
}
