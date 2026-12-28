/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include "statusbar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>

#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/preferences.h"
#include "base/utils/misc.h"
#include "design/designicons.h"
#include "design/designtokens.h"
#include "speedlimitdialog.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    // Below this width only the most important items are shown
    const int NARROW_WIDTH = 620;

    class IconArea final : public QWidget
    {
    public:
        IconArea(const QString &iconName, const Token token, QWidget *parent)
            : QWidget(parent)
            , m_iconName {iconName}
            , m_token {token}
        {
            setFixedSize(Design::Size::ICON, Design::Size::ICON);
        }

    private:
        void paintEvent([[maybe_unused]] QPaintEvent *event) override
        {
            QPainter painter {this};
            Design::paintIcon(&painter, rect(), m_iconName, Design::color(m_token));
        }

        const QString m_iconName;
        const Token m_token;
    };

    QWidget *createItem(const QString &iconName, const Token token, QLabel *label, QWidget *parent)
    {
        auto *item = new QWidget(parent);
        auto *layout = new QHBoxLayout(item);
        layout->setContentsMargins(0, 0, 12, 0);
        layout->setSpacing(6);
        layout->addWidget(new IconArea(iconName, token, item));
        layout->addWidget(label);
        label->setFont(Design::font(TextStyle::Body));
        label->setForegroundRole(QPalette::PlaceholderText);
        return item;
    }

    QPushButton *createSpeedButton(const QString &iconName, const Token token, QWidget *parent)
    {
        auto *button = new QPushButton(Design::icon(iconName, token), {}, parent);
        button->setProperty("kind", u"quiet"_s);
        button->setToolTip(StatusBar::tr("Click to change the speed limits"));
        return button;
    }
}

StatusBar::StatusBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(Design::Size::STATUS_BAR);

    const auto *session = BitTorrent::Session::instance();
    connect(session, &BitTorrent::Session::speedLimitModeChanged, this, &StatusBar::updateAltSpeedsBtn);

    auto *restartLbl = new QLabel(tr("qBittorrent needs to be restarted!"), this);
    m_restartItem = createItem(u"warning"_s, Token::StatusWarning, restartLbl, this);
    restartLbl->setForegroundRole(QPalette::WindowText);
    m_restartItem->hide();

    m_freeDiskSpaceLbl = new QLabel(tr("Free space: N/A"), this);
    m_freeDiskSpaceItem = createItem(u"folder"_s, Token::TextSecondary, m_freeDiskSpaceLbl, this);
    m_DHTLbl = new QLabel(tr("DHT: %1 nodes").arg(0), this);
    m_DHTItem = createItem(u"globe"_s, Token::TextSecondary, m_DHTLbl, this);
    m_externalIPsLbl = new QLabel(tr("External IP: N/A"), this);
    m_externalIPsItem = createItem(u"globe"_s, Token::TextSecondary, m_externalIPsLbl, this);

    m_dlSpeedLbl = createSpeedButton(u"arrow-down"_s, Token::StatusDownloading, this);
    connect(m_dlSpeedLbl, &QAbstractButton::clicked, this, &StatusBar::capSpeed);
    m_upSpeedLbl = createSpeedButton(u"arrow-up"_s, Token::StatusUploading, this);
    connect(m_upSpeedLbl, &QAbstractButton::clicked, this, &StatusBar::capSpeed);

    m_altSpeedsBtn = new QPushButton(this);
    m_altSpeedsBtn->setProperty("kind", u"ghost"_s);
    m_altSpeedsBtn->setIcon(Design::icon(u"gauge"_s, Token::TextPrimary));
    m_altSpeedsBtn->setCheckable(true);
    m_altSpeedsBtn->setAccessibleName(tr("Alternative speed limits"));
    connect(m_altSpeedsBtn, &QAbstractButton::clicked, this, [this]
    {
        // The session tells when the mode has changed
        m_altSpeedsBtn->setChecked(BitTorrent::Session::instance()->isAltGlobalSpeedLimitEnabled());
        emit alternativeSpeedsButtonClicked();
    });

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(17, 1, 8, 0);
    layout->setSpacing(4);
    layout->addWidget(m_restartItem);
    layout->addWidget(m_freeDiskSpaceItem);
    layout->addWidget(m_DHTItem);
    layout->addWidget(m_externalIPsItem);
    layout->addStretch(1);
    layout->addWidget(m_dlSpeedLbl);
    layout->addWidget(m_upSpeedLbl);
    layout->addWidget(m_altSpeedsBtn);

    updateAltSpeedsBtn(session->isAltGlobalSpeedLimitEnabled());
    connect(session, &BitTorrent::Session::statsUpdated, this, &StatusBar::refresh);

    updateItemsVisibility();
    updateFreeDiskSpaceLabel(session->freeDiskSpace());
    connect(session, &BitTorrent::Session::freeDiskSpaceChecked, this, &StatusBar::updateFreeDiskSpaceLabel);

    connect(Preferences::instance(), &Preferences::changed, this, &StatusBar::optionsSaved);
}

void StatusBar::showRestartRequired()
{
    // Restart required notification
    m_restartItem->show();
}

void StatusBar::updateDHTNodesNumber()
{
    m_DHTLbl->setText(tr("DHT: %1 nodes").arg(BitTorrent::Session::instance()->status().dhtNodes));
}

void StatusBar::updateFreeDiskSpaceLabel(const qint64 value)
{
    m_freeDiskSpaceLbl->setText(tr("Free space: ") + Utils::Misc::friendlyUnit(value));
}

QString StatusBar::externalAddressesText()
{
    const QString lastExternalIPv4Address = BitTorrent::Session::instance()->lastExternalIPv4Address();
    const QString lastExternalIPv6Address = BitTorrent::Session::instance()->lastExternalIPv6Address();

    const bool hasIPv4Address = !lastExternalIPv4Address.isEmpty();
    const bool hasIPv6Address = !lastExternalIPv6Address.isEmpty();

    if (hasIPv4Address && hasIPv6Address)
        return tr("External IPs: %1, %2").arg(lastExternalIPv4Address, lastExternalIPv6Address);
    if (hasIPv4Address || hasIPv6Address)
        return tr("External IP: %1%2").arg(lastExternalIPv4Address, lastExternalIPv6Address);
    return tr("External IP: N/A");
}

void StatusBar::updateItemsVisibility()
{
    const auto *pref = Preferences::instance();
    const bool isNarrow = width() < NARROW_WIDTH;
    m_freeDiskSpaceItem->setVisible(pref->isStatusbarFreeDiskSpaceDisplayed());
    m_DHTItem->setVisible(!isNarrow && BitTorrent::Session::instance()->isDHTEnabled());
    m_externalIPsItem->setVisible(!isNarrow && pref->isStatusbarExternalIPDisplayed());
}

void StatusBar::updateSpeedLabels()
{
    const BitTorrent::SessionStatus &sessionStatus = BitTorrent::Session::instance()->status();

    QString dlSpeedLbl = Utils::Misc::friendlyUnit(sessionStatus.payloadDownloadRate, true);
    const int dlSpeedLimit = BitTorrent::Session::instance()->downloadSpeedLimit();
    if (dlSpeedLimit > 0)
        dlSpeedLbl += u" [" + Utils::Misc::friendlyUnit(dlSpeedLimit, true) + u']';
    dlSpeedLbl += u" (" + Utils::Misc::friendlyUnit(sessionStatus.totalPayloadDownload) + u')';
    m_dlSpeedLbl->setText(dlSpeedLbl);

    QString upSpeedLbl = Utils::Misc::friendlyUnit(sessionStatus.payloadUploadRate, true);
    const int upSpeedLimit = BitTorrent::Session::instance()->uploadSpeedLimit();
    if (upSpeedLimit > 0)
        upSpeedLbl += u" [" + Utils::Misc::friendlyUnit(upSpeedLimit, true) + u']';
    upSpeedLbl += u" (" + Utils::Misc::friendlyUnit(sessionStatus.totalPayloadUpload) + u')';
    m_upSpeedLbl->setText(upSpeedLbl);
}

void StatusBar::refresh()
{
    updateDHTNodesNumber();
    m_externalIPsLbl->setText(externalAddressesText());
    updateSpeedLabels();
}

void StatusBar::updateAltSpeedsBtn(const bool alternative)
{
    m_altSpeedsBtn->setChecked(alternative);
    m_altSpeedsBtn->setToolTip(alternative ? tr("Click to switch to regular speed limits") : tr("Click to switch to alternative speed limits"));
    refresh();
}

void StatusBar::capSpeed()
{
    auto *dialog = new SpeedLimitDialog {window()};
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void StatusBar::optionsSaved()
{
    updateItemsVisibility();
}

void StatusBar::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.fillRect(QRect(0, 0, width(), 1), Design::color(Token::BorderDefault));
}

void StatusBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateItemsVisibility();
}
