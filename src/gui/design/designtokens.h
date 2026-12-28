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

#include <QColor>
#include <QEasingCurve>
#include <QFont>

class QPalette;

// The variables of the design file: colors, sizes, text styles and motion.
// Widgets and the style must take their values from here.
namespace Design
{
    enum class Token
    {
        BgApp,
        BgSurface,
        BgRaised,
        BgHover,
        BgSelected,
        BgNavSelected,
        BgFill,
        BgFillHover,
        BgFillPressed,
        BgFillDanger,
        BgOverlay,
        BgTrack,
        BorderDefault,
        BorderField,
        BorderFocus,
        BorderControl,
        TextPrimary,
        TextSecondary,
        TextOnFill,
        TextLink,
        ProgressFill,
        StatusDownloading,
        StatusUploading,
        StatusCompleted,
        StatusQueued,
        StatusWarning,
        StatusStopped,
        StatusError
    };

    enum class TextStyle
    {
        Display,
        PageTitle,
        DialogTitle,
        Section,
        Body,
        BodyMedium,
        Caption,
        CaptionMedium
    };

    enum class Motion
    {
        Instant = 100,
        Quick = 150,
        Base = 200,
        Gentle = 300,
        Slow = 450
    };

    namespace Size
    {
        inline constexpr int CONTROL = 28;
        inline constexpr int ICON = 16;
        inline constexpr int ICON_SIDEBAR = 20;
        inline constexpr int ROW = 44;
        inline constexpr int ROW_COMPACT = 28;
        inline constexpr int SIDEBAR = 248;
        inline constexpr int DETAILS = 380;
        inline constexpr int PAGE_HEADER = 44;
        inline constexpr int STATUS_BAR = 32;
        inline constexpr int RADIUS_CONTROL = 6;
        inline constexpr int RADIUS_PANEL = 12;
        inline constexpr int RADIUS_DIALOG = 16;
    }

    void initialize();

    bool isDark();
    void setColorScheme(Qt::ColorScheme scheme);

    // A custom theme or another widget style brings its own palette. The tokens then follow this palette.
    bool usesPalette();
    void setUsesPalette(bool value);

    QColor color(Token token);
    QColor color(Token token, bool dark);
    QColor blend(const QColor &base, const QColor &over, qreal amount);
    QPalette palette();

    QFont font(TextStyle style);

    bool isMotionReduced();
    int duration(Motion motion);
    QEasingCurve enterCurve();
    QEasingCurve exitCurve();
    QEasingCurve moveCurve();
}
