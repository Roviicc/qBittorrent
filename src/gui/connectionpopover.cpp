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


#include "connectionpopover.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/global.h"
#include "design/designicons.h"
#include "design/designtokens.h"
#include "statusbar.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int POPOVER_WIDTH = 320;
}

ConnectionPopover::ConnectionPopover(QWidget *parent)
    : QFrame(parent, (Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint))
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAccessibleName(tr("Connection status"));
    setFixedWidth(POPOVER_WIDTH);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setFixedSize(Design::Size::ICON, Design::Size::ICON);
    m_titleLabel = new QLabel(this);
    m_titleLabel->setFont(Design::font(TextStyle::Section));
    m_titleLabel->setWordWrap(true);

    const auto createLine = [this]
    {
        auto *label = new QLabel(this);
        label->setFont(Design::font(TextStyle::Body));
        label->setForegroundRole(QPalette::PlaceholderText);
        label->setWordWrap(true);
        return label;
    };
    m_explanationLabel = createLine();
    m_dhtLabel = createLine();
    m_externalIPLabel = createLine();
    m_externalIPLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *optionsButton = new QPushButton(tr("Connection options"), this);
    connect(optionsButton, &QPushButton::clicked, this, [this]
    {
        hide();
        emit connectionOptionsRequested();
    });

    auto *titleLayout = new QHBoxLayout;
    titleLayout->setSpacing(8);
    titleLayout->addWidget(m_iconLabel);
    titleLayout->addWidget(m_titleLabel, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(8);
    layout->addLayout(titleLayout);
    layout->addSpacing(4);
    layout->addWidget(m_explanationLabel);
    layout->addWidget(m_dhtLabel);
    layout->addWidget(m_externalIPLabel);
    layout->addSpacing(4);
    layout->addWidget(optionsButton, 0, Qt::AlignLeft);

    connect(BitTorrent::Session::instance(), &BitTorrent::Session::statsUpdated, this, [this]
    {
        if (isVisible())
            refresh();
    });
}

ConnectionPopover::Status ConnectionPopover::currentStatus()
{
    const auto *session = BitTorrent::Session::instance();
    if (!session->isListening())
        return Status::Offline;
    return session->status().hasIncomingConnections ? Status::Online : Status::NoDirectConnections;
}

QString ConnectionPopover::statusName(const Status status)
{
    switch (status)
    {
    case Status::Offline:
        return tr("Offline");
    case Status::NoDirectConnections:
        return tr("Limited", "No other peer can connect to this computer");
    case Status::Online:
        return StatusBar::tr("Online");
    }
    return {};
}

void ConnectionPopover::popup(const QWidget *button)
{
    refresh();
    adjustSize();

    QPoint position = button->mapToGlobal(QPoint((isRightToLeft() ? (button->width() - width()) : 0), -(height() + 4)));
    const QRect available = button->screen()->availableGeometry();
    position.setX(qBound(available.left(), position.x(), qMax(available.left(), (available.right() - width()))));
    position.setY(qMax(available.top(), position.y()));
    move(position);
    show();
}

void ConnectionPopover::refresh()
{
    const Status status = currentStatus();

    const Token token = (status == Status::Online) ? Token::StatusDownloading
            : ((status == Status::Offline) ? Token::StatusError : Token::StatusWarning);
    const QString iconName = (status == Status::Online) ? u"globe"_s : u"warning"_s;
    m_iconLabel->setPixmap(Design::icon(iconName, token).pixmap(QSize(Design::Size::ICON, Design::Size::ICON), devicePixelRatio()));
    m_titleLabel->setText(StatusBar::tr("Connection Status:") + u' ' + statusName(status));

    switch (status)
    {
    case Status::Offline:
        m_explanationLabel->setText(StatusBar::tr("Offline. This usually means that qBittorrent failed to listen on the selected port for incoming connections."));
        break;
    case Status::NoDirectConnections:
        m_explanationLabel->setText(StatusBar::tr("No direct connections. This may indicate network configuration problems."));
        break;
    case Status::Online:
        break;
    }
    m_explanationLabel->setVisible(status != Status::Online);

    const auto *session = BitTorrent::Session::instance();
    m_dhtLabel->setVisible(session->isDHTEnabled());
    m_dhtLabel->setText(StatusBar::tr("DHT: %1 nodes").arg(session->status().dhtNodes));
    m_externalIPLabel->setText(StatusBar::externalAddressesText());
}

void ConnectionPopover::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Design::color(Token::BorderControl));
    painter.setBrush(Design::color(Token::BgRaised));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Design::Size::RADIUS_PANEL, Design::Size::RADIUS_PANEL);
}
