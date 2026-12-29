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


#include "panels.h"

#include <QPainter>
#include <QPropertyAnimation>

#include "designtokens.h"

using Design::Token;

void ContentPanel::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Design::color(Token::BorderDefault));
    painter.setBrush(Design::color(Token::BgSurface));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Design::Size::RADIUS_PANEL, Design::Size::RADIUS_PANEL);
}

void SidePanel::setFloating(const bool value)
{
    m_isFloating = value;
    setContentsMargins((value ? QMargins(1, 0, 0, 0) : QMargins()));
    update();
}

void SidePanel::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.fillRect(rect(), Design::color(Token::BgSurface));
    if (m_isFloating)
        painter.fillRect(QRect((isRightToLeft() ? (width() - 1) : 0), 0, 1, height()), Design::color(Token::BorderDefault));
}

void Scrim::mousePressEvent([[maybe_unused]] QMouseEvent *event)
{
    emit clicked();
}

void Scrim::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.fillRect(rect(), Design::color(Token::BgOverlay));
}

void Design::slideIn(QWidget *panel, const QPoint &offset)
{
    if (isMotionReduced())
        return;

    auto *animation = new QPropertyAnimation(panel, "pos", panel);
    animation->setDuration(duration(Motion::Base));
    animation->setEasingCurve(enterCurve());
    animation->setStartValue(panel->pos() + offset);
    animation->setEndValue(panel->pos());
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}
