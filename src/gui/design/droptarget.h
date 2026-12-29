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

#include <QStringList>
#include <QTimer>
#include <QWidget>

#include "base/path.h"

class QDropEvent;
class QMimeData;

// Covers the page while something is dragged over the window. One half adds torrents, the other half creates one.
class DropTarget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DropTarget)

public:
    explicit DropTarget(QWidget *parent);

    // The window calls these for the places that the target does not cover
    void handleDragEnter(QDropEvent *event);
    void handleDragLeave();
    void handleDrop(QDropEvent *event);

signals:
    void torrentsDropped(const QStringList &sources);
    void contentDropped(const Path &path);

private:
    enum class Side
    {
        AddTorrent,
        CreateTorrent
    };

    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    void readData(const QMimeData *data);
    void finish(QDropEvent *event, Side side);
    void setActiveSide(Side side);
    Side sideAt(const QPoint &position) const;
    QRect sideRect(Side side) const;

    QStringList m_torrentSources;
    Path m_contentPath;
    Side m_activeSide = Side::AddTorrent;
    QTimer m_hideTimer;
};
