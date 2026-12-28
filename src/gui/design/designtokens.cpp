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

#include "designtokens.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPalette>
#include <QPointF>
#include <QStyle>
#include <QStyleHints>

#ifdef QBT_USES_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#endif

#include "base/global.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

namespace
{
    Qt::ColorScheme m_colorScheme = Qt::ColorScheme::Unknown;
    bool m_usesPalette = false;
#ifndef Q_OS_WIN
    bool m_isMotionReduced = false;
#endif

    struct TokenValue
    {
        QRgb light;
        QRgb dark;
    };

    // Keep the order of `Design::Token`
    constexpr TokenValue TOKENS[] =
    {
        {0xfff5f5f5, 0xff0a0a0a}, // BgApp
        {0xfffcfcfc, 0xff171717}, // BgSurface
        {0xffffffff, 0xff1e1e1e}, // BgRaised
        {0xfff5f5f5, 0xff262626}, // BgHover
        {0xfff0f6fe, 0xff0e1f36}, // BgSelected
        {0xffe5e5e5, 0xff262626}, // BgNavSelected
        {0xff076cda, 0xff076cda}, // BgFill
        {0xff005cbd, 0xff005cbd}, // BgFillHover
        {0xff004b9d, 0xff004b9d}, // BgFillPressed
        {0xffc10007, 0xffc10007}, // BgFillDanger
        {0x4d000000, 0x4d000000}, // BgOverlay
        {0xffe5e5e5, 0xff404040}, // BgTrack
        {0xffe5e5e5, 0xff262626}, // BorderDefault
        {0xff737373, 0xff737373}, // BorderField
        {0xff076cda, 0xff6da2ea}, // BorderFocus
        {0xffe5e5e5, 0xff404040}, // BorderControl
        {0xff1e1e1e, 0xfff0f0f0}, // TextPrimary
        {0xff525252, 0xffa1a1a1}, // TextSecondary
        {0xffffffff, 0xffffffff}, // TextOnFill
        {0xff076cda, 0xff6da2ea}, // TextLink
        {0xff076cda, 0xff6da2ea}, // ProgressFill
        {0xff008236, 0xff00c951}, // StatusDownloading
        {0xff076cda, 0xff6da2ea}, // StatusUploading
        {0xff7f22fe, 0xffa684ff}, // StatusCompleted
        {0xff894b00, 0xfffcc800}, // StatusQueued
        {0xffbb4d00, 0xfffd9a00}, // StatusWarning
        {0xff525252, 0xffa1a1a1}, // StatusStopped
        {0xffc10007, 0xffff6467}  // StatusError
    };

    QColor paletteColor(const Design::Token token)
    {
        using Design::Token;

        const QPalette palette = QApplication::palette();
        const QColor window = palette.color(QPalette::Window);
        const QColor base = palette.color(QPalette::Base);
        const QColor text = palette.color(QPalette::Text);
        const QColor windowText = palette.color(QPalette::WindowText);
        const QColor highlight = palette.color(QPalette::Highlight);

        switch (token)
        {
        case Token::BgApp:
            return window;
        case Token::BgSurface:
        case Token::BgRaised:
            return base;
        case Token::BgHover:
            return Design::blend(base, text, 0.06);
        case Token::BgSelected:
            return Design::blend(base, highlight, 0.18);
        case Token::BgNavSelected:
            return Design::blend(window, windowText, 0.12);
        case Token::BgFill:
            return highlight;
        case Token::BgFillHover:
            return highlight.darker(110);
        case Token::BgFillPressed:
            return highlight.darker(125);
        case Token::BgTrack:
        case Token::BorderDefault:
        case Token::BorderControl:
            return Design::blend(base, text, 0.16);
        case Token::BorderField:
            return Design::blend(base, text, 0.55);
        case Token::TextPrimary:
            return text;
        case Token::TextSecondary:
            return Design::blend(base, text, 0.72);
        case Token::TextOnFill:
            return palette.color(QPalette::HighlightedText);
        case Token::BorderFocus:
        case Token::ProgressFill:
            return highlight;
        case Token::TextLink:
            return palette.color(QPalette::Link);
        default:
            return {};
        }
    }

#ifdef QBT_USES_DBUS
    // The settings portal gives the "reduce motion" preference of most Linux desktops
    QVariant readPortalSetting(const QString &group, const QString &key)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(u"org.freedesktop.portal.Desktop"_s, u"/org/freedesktop/portal/desktop"_s
                , u"org.freedesktop.portal.Settings"_s, u"Read"_s);
        message << group << key;
        const QDBusReply<QVariant> reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 500);
        if (!reply.isValid())
            return {};

        QVariant value = reply.value();
        while (value.canConvert<QDBusVariant>())
            value = value.value<QDBusVariant>().variant();
        return value;
    }

    bool readMotionPreference()
    {
        if (!QDBusConnection::sessionBus().isConnected())
            return false;

        if (readPortalSetting(u"org.freedesktop.appearance"_s, u"reduced-motion"_s).toUInt() == 1)
            return true;
        const QVariant animations = readPortalSetting(u"org.gnome.desktop.interface"_s, u"enable-animations"_s);
        return animations.isValid() && !animations.toBool();
    }
#endif

    QEasingCurve bezier(const QPointF &c1, const QPointF &c2)
    {
        QEasingCurve curve {QEasingCurve::BezierSpline};
        curve.addCubicBezierSegment(c1, c2, {1, 1});
        return curve;
    }
}

void Design::initialize()
{
    for (const QString &name : {u"Inter-Regular"_s, u"Inter-Medium"_s, u"Inter-SemiBold"_s})
        QFontDatabase::addApplicationFont(u":/fonts/" + name + u".otf");
    QApplication::setFont(font(TextStyle::Body));

#if defined(Q_OS_MACOS)
    m_isMotionReduced = MacUtils::isMotionReduced();
#elif defined(QBT_USES_DBUS)
    m_isMotionReduced = readMotionPreference();
#endif
}

bool Design::isDark()
{
    if (m_usesPalette)
    {
        const QPalette palette = QApplication::palette();
        return (palette.color(QPalette::Active, QPalette::Base).lightness() < 127);
    }

    if (m_colorScheme != Qt::ColorScheme::Unknown)
        return (m_colorScheme == Qt::ColorScheme::Dark);
    return (QApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
}

void Design::setColorScheme(const Qt::ColorScheme scheme)
{
    m_colorScheme = scheme;
}

bool Design::usesPalette()
{
    return m_usesPalette;
}

void Design::setUsesPalette(const bool value)
{
    m_usesPalette = value;
}

QColor Design::color(const Token token)
{
    if (m_usesPalette)
    {
        if (const QColor result = paletteColor(token); result.isValid())
            return result;
    }
    return color(token, isDark());
}

QColor Design::color(const Token token, const bool dark)
{
    const TokenValue &value = TOKENS[static_cast<int>(token)];
    return QColor::fromRgba(dark ? value.dark : value.light);
}

QColor Design::blend(const QColor &base, const QColor &over, const qreal amount)
{
    const auto mix = [amount](const float a, const float b) { return static_cast<float>(a + ((b - a) * amount)); };
    return QColor::fromRgbF(mix(base.redF(), over.redF()), mix(base.greenF(), over.greenF()), mix(base.blueF(), over.blueF()));
}

QPalette Design::palette()
{
    const bool dark = isDark();
    const auto get = [dark](const Token token) { return color(token, dark); };

    QPalette palette;
    const auto set = [&palette](const QPalette::ColorRole role, const QColor &value)
    {
        palette.setColor(QPalette::All, role, value);
    };
    set(QPalette::Window, get(Token::BgSurface));
    set(QPalette::WindowText, get(Token::TextPrimary));
    set(QPalette::Base, get(Token::BgSurface));
    set(QPalette::AlternateBase, get(Token::BgHover));
    set(QPalette::Text, get(Token::TextPrimary));
    set(QPalette::PlaceholderText, get(Token::TextSecondary));
    set(QPalette::Button, get(Token::BgRaised));
    set(QPalette::ButtonText, get(Token::TextPrimary));
    set(QPalette::BrightText, get(Token::StatusError));
    set(QPalette::ToolTipBase, color(Token::TextPrimary, false));
    set(QPalette::ToolTipText, color(Token::TextOnFill, false));
    // Text selected in a field is drawn on the fill color. Lists paint their own selection.
    set(QPalette::Highlight, get(Token::BgFill));
    set(QPalette::HighlightedText, get(Token::TextOnFill));
    set(QPalette::Accent, get(Token::BgFill));
    set(QPalette::Link, get(Token::TextLink));
    set(QPalette::LinkVisited, get(Token::TextLink));
    set(QPalette::Light, get(Token::BgRaised));
    set(QPalette::Midlight, get(Token::BgHover));
    set(QPalette::Mid, get(Token::BorderDefault));
    set(QPalette::Dark, get(Token::BorderField));
    set(QPalette::Shadow, dark ? QColor(0, 0, 0) : get(Token::BorderField));

    const QColor disabledText = blend(get(Token::BgSurface), get(Token::TextPrimary), 0.45);
    for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::PlaceholderText})
        palette.setColor(QPalette::Disabled, role, disabledText);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, get(Token::BgTrack));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabledText);
    return palette;
}

QFont Design::font(const TextStyle style)
{
    QFont font {u"Inter"_s};
    const auto set = [&font](const int size, const QFont::Weight weight)
    {
        font.setPixelSize(size);
        font.setWeight(weight);
    };

    switch (style)
    {
    case TextStyle::Display:
        set(36, QFont::DemiBold);
        break;
    case TextStyle::PageTitle:
        set(24, QFont::DemiBold);
        break;
    case TextStyle::DialogTitle:
        set(18, QFont::DemiBold);
        break;
    case TextStyle::Section:
        set(13, QFont::DemiBold);
        break;
    case TextStyle::Body:
        set(13, QFont::Normal);
        break;
    case TextStyle::BodyMedium:
        set(13, QFont::Medium);
        break;
    case TextStyle::Caption:
        set(12, QFont::Normal);
        break;
    case TextStyle::CaptionMedium:
        set(12, QFont::Medium);
        break;
    }
    return font;
}

bool Design::isMotionReduced()
{
#ifdef Q_OS_WIN
    // "Animation effects" in the system settings
    return !QApplication::isEffectEnabled(Qt::UI_General);
#else
    return m_isMotionReduced;
#endif
}

int Design::duration(const Motion motion)
{
    return isMotionReduced() ? 0 : static_cast<int>(motion);
}

QEasingCurve Design::enterCurve()
{
    return bezier({0.22, 1.0}, {0.36, 1.0});
}

QEasingCurve Design::exitCurve()
{
    return bezier({0.55, 0.0}, {1.0, 0.45});
}

QEasingCurve Design::moveCurve()
{
    return bezier({0.65, 0.0}, {0.35, 1.0});
}
