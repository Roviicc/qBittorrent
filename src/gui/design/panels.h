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

#include <QWidget>

// The rounded area next to the sidebar. It holds the current page.
class ContentPanel final : public QWidget
{
public:
    using QWidget::QWidget;

private:
    void paintEvent(QPaintEvent *event) override;
};

// The surface behind the details of a torrent
class SidePanel final : public QWidget
{
public:
    using QWidget::QWidget;

    // A floating panel lies over the page and has a border on its inner side
    void setFloating(bool value);

private:
    void paintEvent(QPaintEvent *event) override;

    bool m_isFloating = false;
};

// Darkens the page behind a panel. A click on it closes the panel.
class Scrim final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Scrim)

public:
    using QWidget::QWidget;

signals:
    void clicked();

private:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
};

namespace Design
{
    // Moves a panel the last few pixels to its place. Does nothing if the user prefers less motion.
    void slideIn(QWidget *panel, const QPoint &offset);
}
