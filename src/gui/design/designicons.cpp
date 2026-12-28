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

#include "designicons.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPixmapCache>
#include <QSvgRenderer>

#include "base/global.h"

namespace
{
    QPixmap tintedPixmap(const QString &name, const QSize &size, const QColor &color)
    {
        const QString key = u"design/%1/%2x%3/%4"_s.arg(name, QString::number(size.width()), QString::number(size.height()), color.name(QColor::HexArgb));
        QPixmap pixmap;
        if (QPixmapCache::find(key, &pixmap))
            return pixmap;

        QSvgRenderer renderer {u":/icons/design/" + name + u".svg"};
        if (!renderer.isValid())
            return {};

        pixmap = QPixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter {&pixmap};
        renderer.render(&painter);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), color);
        painter.end();

        QPixmapCache::insert(key, pixmap);
        return pixmap;
    }

    class DesignIconEngine final : public QIconEngine
    {
    public:
        DesignIconEngine(const QString &name, const Design::Token token)
            : m_name {name}
            , m_token {token}
        {
        }

        void paint(QPainter *painter, const QRect &rect, const QIcon::Mode mode, const QIcon::State state) override
        {
            const qreal scale = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
            painter->drawPixmap(rect, scaledPixmap(rect.size() * scale, mode, state, scale));
        }

        QPixmap pixmap(const QSize &size, const QIcon::Mode mode, const QIcon::State state) override
        {
            return scaledPixmap(size, mode, state, 1.0);
        }

        QPixmap scaledPixmap(const QSize &size, const QIcon::Mode mode, [[maybe_unused]] const QIcon::State state, const qreal scale) override
        {
            QColor color = Design::color(m_token);
            if (mode == QIcon::Disabled)
                color.setAlphaF(0.45f);
            QPixmap pixmap = tintedPixmap(m_name, size, color);
            pixmap.setDevicePixelRatio(scale);
            return pixmap;
        }

        QIconEngine *clone() const override
        {
            return new DesignIconEngine(m_name, m_token);
        }

        QString key() const override
        {
            return u"qbt-design"_s;
        }

        QString iconName() override
        {
            return m_name;
        }

        bool isNull() override
        {
            return false;
        }

    private:
        const QString m_name;
        const Design::Token m_token;
    };

    struct IconMapping
    {
        QString name;
        Design::Token token = Design::Token::TextSecondary;
    };

    const QHash<QString, IconMapping> &iconMappings()
    {
        using Design::Token;

        static const QHash<QString, IconMapping> mappings
        {
            {u"application-exit"_s, {u"close"_s}},
            {u"application-rss"_s, {u"rss"_s}},
            {u"application-url"_s, {u"globe"_s}},
            {u"browser-cookies"_s, {u"globe"_s}},
            {u"chart-line"_s, {u"chart"_s}},
            {u"checked-completed"_s, {u"check-circle"_s, Token::StatusCompleted}},
            {u"configure"_s, {u"settings"_s}},
            {u"connected"_s, {u"globe"_s}},
            {u"dialog-warning"_s, {u"warning"_s, Token::StatusWarning}},
            {u"directory"_s, {u"folder-open"_s}},
            {u"disconnected"_s, {u"error-circle"_s, Token::StatusError}},
            {u"download"_s, {u"arrow-down"_s, Token::StatusDownloading}},
            {u"downloading"_s, {u"arrow-down-circle"_s, Token::StatusDownloading}},
            {u"downloadingMetadata"_s, {u"magnet"_s, Token::StatusDownloading}},
            {u"edit-clear"_s, {u"trash"_s}},
            {u"edit-copy"_s, {u"copy"_s}},
            {u"edit-find"_s, {u"search"_s}},
            {u"edit-rename"_s, {u"file-text"_s}},
            {u"error"_s, {u"error-circle"_s, Token::StatusError}},
            {u"filter-active"_s, {u"arrow-down-circle"_s}},
            {u"filter-all"_s, {u"list"_s}},
            {u"filter-inactive"_s, {u"minus"_s}},
            {u"filter-stalled"_s, {u"stalled"_s}},
            {u"firewalled"_s, {u"shield-alert"_s, Token::StatusWarning}},
            {u"folder-documents"_s, {u"folder-open"_s}},
            {u"folder-new"_s, {u"plus"_s}},
            {u"folder-remote"_s, {u"download"_s}},
            {u"force-recheck"_s, {u"refresh"_s}},
            {u"go-bottom"_s, {u"chevron-down"_s}},
            {u"go-down"_s, {u"arrow-down"_s}},
            {u"go-top"_s, {u"chevron-up"_s}},
            {u"go-up"_s, {u"arrow-up"_s}},
            {u"hash"_s, {u"copy"_s}},
            {u"help-about"_s, {u"info-circle"_s}},
            {u"help-contents"_s, {u"file-text"_s}},
            {u"insert-link"_s, {u"link"_s}},
            {u"ip-blocked"_s, {u"shield-alert"_s}},
            {u"list-add"_s, {u"plus"_s}},
            {u"list-remove"_s, {u"trash"_s}},
            {u"loading"_s, {u"refresh"_s}},
            {u"mail-inbox"_s, {u"download"_s}},
            {u"name"_s, {u"file-text"_s}},
            {u"network-connect"_s, {u"globe"_s}},
            {u"network-server"_s, {u"server"_s}},
            {u"object-locked"_s, {u"lock"_s}},
            {u"pause-session"_s, {u"pause"_s}},
            {u"open-url"_s, {u"external-link"_s}},
            {u"paused"_s, {u"pause"_s}},
            {u"peers"_s, {u"peers"_s}},
            {u"peers-add"_s, {u"plus"_s}},
            {u"peers-remove"_s, {u"close"_s}},
            {u"plugins"_s, {u"plugin"_s}},
            {u"preferences-advanced"_s, {u"sliders"_s}},
            {u"preferences-bittorrent"_s, {u"peers"_s}},
            {u"preferences-desktop"_s, {u"brush"_s}},
            {u"preferences-webui"_s, {u"server"_s}},
            {u"missingFiles"_s, {u"warning"_s, Token::StatusError}},
            {u"queue"_s, {u"list"_s}},
            {u"queued"_s, {u"clock"_s, Token::StatusQueued}},
            {u"ratio"_s, {u"chart"_s}},
            {u"reannounce"_s, {u"tracker"_s}},
            {u"rss_read_article"_s, {u"file-text"_s}},
            {u"rss_unread_article"_s, {u"file-text-filled"_s, Token::TextLink}},
            {u"security-high"_s, {u"lock"_s}},
            {u"security-low"_s, {u"shield-alert"_s}},
            {u"set-location"_s, {u"pin"_s}},
            {u"slow"_s, {u"gauge-filled"_s, Token::TextLink}},
            {u"slow_off"_s, {u"gauge"_s}},
            {u"speedometer"_s, {u"gauge"_s}},
            {u"stalledDL"_s, {u"stalled"_s, Token::StatusDownloading}},
            {u"stalledUP"_s, {u"arrow-up-circle"_s, Token::StatusUploading}},
            {u"stopped"_s, {u"stop"_s, Token::StatusStopped}},
            {u"system-log-out"_s, {u"external-link"_s}},
            {u"tags"_s, {u"tag"_s}},
            {u"task-complete"_s, {u"check-circle"_s}},
            {u"task-reject"_s, {u"close"_s}},
            {u"torrent-creator"_s, {u"file"_s}},
            {u"torrent-magnet"_s, {u"magnet"_s}},
            {u"torrent-start"_s, {u"play"_s}},
            {u"torrent-download"_s, {u"download"_s}},
            {u"torrent-export"_s, {u"external-link"_s}},
            {u"torrent-options"_s, {u"sliders"_s}},
            {u"torrent-start-forced"_s, {u"arrow-up-circle"_s}},
            {u"torrent-stop"_s, {u"stop"_s}},
            {u"tracker-error"_s, {u"error-circle"_s, Token::StatusError}},
            {u"tracker-warning"_s, {u"warning"_s, Token::StatusWarning}},
            {u"trackerless"_s, {u"tracker"_s}},
            {u"trackers"_s, {u"tracker"_s}},
            {u"upload"_s, {u"arrow-up"_s, Token::StatusUploading}},
            {u"uploading"_s, {u"arrow-up-circle"_s, Token::StatusUploading}},
            {u"view-categories"_s, {u"folder"_s}},
            {u"view-preview"_s, {u"eye"_s}},
            {u"view-refresh"_s, {u"refresh"_s}},
            {u"view-statistics"_s, {u"chart"_s}},
            {u"wallet-open"_s, {u"external-link"_s}}
        };
        return mappings;
    }
}

QIcon Design::icon(const QString &name, const Token token)
{
    return QIcon(new DesignIconEngine(name, token));
}

QIcon Design::iconForId(const QString &iconId)
{
    const auto iter = iconMappings().constFind(iconId);
    return (iter != iconMappings().cend()) ? icon(iter->name, iter->token) : QIcon();
}

bool Design::isDesignIcon(const QIcon &icon)
{
    const QString name = icon.name();
    return !name.isEmpty() && QFile::exists(u":/icons/design/" + name + u".svg");
}

QIcon Design::sidebarIconForId(const QString &iconId)
{
    const QString path = u":/icons/design/sidebar/" + iconId + u".svg";
    return QFile::exists(path) ? QIcon(path) : QIcon();
}

void Design::paintIcon(QPainter *painter, const QRectF &rect, const QString &name, const QColor &color)
{
    const qreal scale = painter->device()->devicePixelRatio();
    const QPixmap pixmap = tintedPixmap(name, (rect.size() * scale).toSize(), color);
    painter->drawPixmap(rect, pixmap, pixmap.rect());
}
