/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2024  Vladimir Golovnev <glassez@yandex.ru>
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
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301,
 * USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If
 * you modify file(s), you may extend this exception to your version of the
 * file(s), but you are not obligated to do so. If you do not wish to do so,
 * delete this exception statement from your version.
 */

#pragma once

#include <QColor>
#include <QHash>
#include <QPalette>
#include <QSet>
#include <QString>

#include "base/global.h"
#include "design/designtokens.h"

inline const QString CONFIG_FILE_NAME = u"config.json"_s;
inline const QString STYLESHEET_FILE_NAME = u"stylesheet.qss"_s;
inline const QString KEY_COLORS = u"colors"_s;
inline const QString KEY_COLORS_LIGHT = u"colors.light"_s;
inline const QString KEY_COLORS_DARK = u"colors.dark"_s;

struct UIThemeColor
{
    QColor light;
    QColor dark;
};

inline UIThemeColor themeColor(const Design::Token token)
{
    return {Design::color(token, false), Design::color(token, true)};
}

inline QHash<QString, UIThemeColor> defaultUIThemeColors()
{
    using Design::Token;

    return {
        {u"Log.TimeStamp"_s, themeColor(Token::TextSecondary)},
        {u"Log.Normal"_s, {{}, {}}},
        {u"Log.Info"_s, themeColor(Token::TextLink)},
        {u"Log.Warning"_s, themeColor(Token::StatusWarning)},
        {u"Log.Critical"_s, themeColor(Token::StatusError)},
        {u"Log.BannedPeer"_s, themeColor(Token::StatusError)},

        {u"RSS.ReadArticle"_s, {{}, {}}},
        {u"RSS.UnreadArticle"_s, {{}, {}}},

        {u"TransferList.Downloading"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.StalledDownloading"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.DownloadingMetadata"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.ForcedDownloadingMetadata"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.ForcedDownloading"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.Uploading"_s, themeColor(Token::StatusUploading)},
        {u"TransferList.StalledUploading"_s, themeColor(Token::StatusUploading)},
        {u"TransferList.ForcedUploading"_s, themeColor(Token::StatusUploading)},
        {u"TransferList.QueuedDownloading"_s, themeColor(Token::StatusQueued)},
        {u"TransferList.QueuedUploading"_s, themeColor(Token::StatusQueued)},
        {u"TransferList.CheckingDownloading"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.CheckingUploading"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.CheckingResumeData"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.StoppedDownloading"_s, themeColor(Token::StatusStopped)},
        {u"TransferList.StoppedUploading"_s, themeColor(Token::StatusCompleted)},
        {u"TransferList.Moving"_s, themeColor(Token::StatusDownloading)},
        {u"TransferList.MissingFiles"_s, themeColor(Token::StatusError)},
        {u"TransferList.Error"_s, themeColor(Token::StatusError)},

        {u"PiecesBar.Border"_s, {{}, {}}},
        {u"PiecesBar.Piece"_s, {{}, {}}},
        {u"PiecesBar.PartialPiece"_s, {{}, {}}},
        {u"PiecesBar.MissingPiece"_s, {{}, {}}},

        {u"ProgressBar"_s, {{}, {}}}
    };
}

// Palette isn't customizable in default theme
inline QHash<QString, UIThemeColor> defaultPaletteColors()
{
    return {
        {u"Palette.Window"_s, {{}, {}}},
        {u"Palette.WindowText"_s, {{}, {}}},
        {u"Palette.Base"_s, {{}, {}}},
        {u"Palette.AlternateBase"_s, {{}, {}}},
        {u"Palette.Text"_s, {{}, {}}},
        {u"Palette.ToolTipBase"_s, {{}, {}}},
        {u"Palette.ToolTipText"_s, {{}, {}}},
        {u"Palette.BrightText"_s, {{}, {}}},
        {u"Palette.Highlight"_s, {{}, {}}},
        {u"Palette.HighlightedText"_s, {{}, {}}},
        {u"Palette.Button"_s, {{}, {}}},
        {u"Palette.ButtonText"_s, {{}, {}}},
        {u"Palette.Link"_s, {{}, {}}},
        {u"Palette.LinkVisited"_s, {{}, {}}},
        {u"Palette.Light"_s, {{}, {}}},
        {u"Palette.Midlight"_s, {{}, {}}},
        {u"Palette.Mid"_s, {{}, {}}},
        {u"Palette.Dark"_s, {{}, {}}},
        {u"Palette.Shadow"_s, {{}, {}}},
        {u"Palette.WindowTextDisabled"_s, {{}, {}}},
        {u"Palette.TextDisabled"_s, {{}, {}}},
        {u"Palette.ToolTipTextDisabled"_s, {{}, {}}},
        {u"Palette.BrightTextDisabled"_s, {{}, {}}},
        {u"Palette.HighlightedTextDisabled"_s, {{}, {}}},
        {u"Palette.ButtonTextDisabled"_s, {{}, {}}}
    };
}

inline QSet<QString> defaultUIThemeIcons()
{
    return {
        u"application-exit"_s,
        u"application-rss"_s,
        u"application-url"_s,
        u"browser-cookies"_s,
        u"chart-line"_s,
        u"checked-completed"_s,
        u"configure"_s,
        u"connected"_s,
        u"dialog-warning"_s,
        u"directory"_s,
        u"disconnected"_s,
        u"download"_s,
        u"downloading"_s,
        u"edit-clear"_s,
        u"edit-copy"_s,
        u"edit-find"_s,
        u"edit-rename"_s,
        u"error"_s,
        u"fileicon"_s,
        u"filter-active"_s,
        u"filter-all"_s,
        u"filter-inactive"_s,
        u"filter-stalled"_s,
        u"firewalled"_s,
        u"folder-documents"_s,
        u"folder-new"_s,
        u"folder-remote"_s,
        u"force-recheck"_s,
        u"go-bottom"_s,
        u"go-down"_s,
        u"go-top"_s,
        u"go-up"_s,
        u"hash"_s,
        u"help-about"_s,
        u"help-contents"_s,
        u"insert-link"_s,
        u"ip-blocked"_s,
        u"list-add"_s,
        u"list-remove"_s,
        u"loading"_s,
        u"mail-inbox"_s,
        u"name"_s,
        u"network-connect"_s,
        u"network-server"_s,
        u"object-locked"_s,
        u"pause-session"_s,
        u"paused"_s,
        u"peers"_s,
        u"peers-add"_s,
        u"peers-remove"_s,
        u"plugins"_s,
        u"preferences-advanced"_s,
        u"preferences-bittorrent"_s,
        u"preferences-desktop"_s,
        u"preferences-webui"_s,
        u"qbittorrent-tray"_s,
        u"qbittorrent-tray-mono"_s,
        u"queued"_s,
        u"ratio"_s,
        u"reannounce"_s,
        u"rss_read_article"_s,
        u"rss_unread_article"_s,
        u"security-high"_s,
        u"security-low"_s,
        u"set-location"_s,
        u"slow"_s,
        u"slow_off"_s,
        u"speedometer"_s,
        u"stalledDL"_s,
        u"stalledUP"_s,
        u"stopped"_s,
        u"system-log-out"_s,
        u"tags"_s,
        u"task-complete"_s,
        u"task-reject"_s,
        u"torrent-creator"_s,
        u"torrent-magnet"_s,
        u"torrent-start"_s,
        u"torrent-start-forced"_s,
        u"torrent-stop"_s,
        u"tracker-error"_s,
        u"tracker-warning"_s,
        u"trackerless"_s,
        u"trackers"_s,
        u"upload"_s,
        u"view-categories"_s,
        u"view-preview"_s,
        u"view-refresh"_s,
        u"view-statistics"_s,
        u"wallet-open"_s
    };
}
