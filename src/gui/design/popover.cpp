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

#include "popover.h"

#include <QPainter>
#include <QScreen>

#include "designtokens.h"

using Design::Token;

namespace
{
    const int DISTANCE = 4;
}

Popover::Popover(QWidget *parent)
    : QFrame(parent, (Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint))
{
    setAttribute(Qt::WA_TranslucentBackground);
}

void Popover::popup(const QWidget *button, const Qt::Edge edge)
{
    adjustSize();

    // Inside the window, if the window is large enough
    const QRect windowArea = button->window()->frameGeometry().intersected(button->screen()->availableGeometry()).adjusted(DISTANCE, DISTANCE, -DISTANCE, -DISTANCE);
    const QRect available = ((windowArea.width() >= width()) && (windowArea.height() >= height()))
            ? windowArea : button->screen()->availableGeometry();
    const QPoint topLeft = button->mapToGlobal(QPoint((isRightToLeft() ? (button->width() - width()) : 0), 0));
    const int above = topLeft.y() - height() - DISTANCE;
    const int below = topLeft.y() + button->height() + DISTANCE;
    const bool isAbove = (edge == Qt::TopEdge) ? (above >= available.top()) : ((below + height()) > available.bottom());

    move(qBound(available.left(), topLeft.x(), qMax(available.left(), (available.right() - width())))
            , qMax(available.top(), (isAbove ? above : below)));
    show();
}

void Popover::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Design::color(Token::BorderControl));
    painter.setBrush(Design::color(Token::BgRaised));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Design::Size::RADIUS_PANEL, Design::Size::RADIUS_PANEL);
}
