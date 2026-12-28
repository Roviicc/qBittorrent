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


#include "navigationsidebar.h"

#include <QEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QStyleOption>
#include <QVBoxLayout>

#include "base/global.h"
#include "designicons.h"
#include "designstyle.h"
#include "designtokens.h"
#include "sidebaritemdelegate.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int PADDING = 8;
    const int LOGO_SIZE = 20;

    bool hasKeyboardFocus(const QWidget *widget)
    {
        QStyleOption option;
        option.initFrom(widget);
        return option.state.testFlags(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange);
    }
}

SidebarButton::SidebarButton(const QString &iconName, const QString &text, QWidget *parent)
    : QAbstractButton(parent)
{
    setIconName(iconName);
    setText(text);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void SidebarButton::setIconName(const QString &iconName)
{
    setIcon(Design::icon(iconName));
}

void SidebarButton::setCount(const int count)
{
    if (count == m_count)
        return;

    m_count = count;
    setAccessibleDescription((m_count > 0) ? QString::number(m_count) : QString());
    update();
}

void SidebarButton::setHighlightedWhenChecked(const bool value)
{
    m_isHighlightedWhenChecked = value;
    update();
}

QSize SidebarButton::sizeHint() const
{
    const int textWidth = QFontMetrics(Design::font(TextStyle::BodyMedium)).horizontalAdvance(text());
    return {(textWidth + Design::Size::ICON_SIDEBAR + (3 * PADDING)), qMax(Design::Size::CONTROL, (fontMetrics().height() + 8))};
}

QSize SidebarButton::minimumSizeHint() const
{
    return {Design::Size::CONTROL, sizeHint().height()};
}

bool SidebarButton::event(QEvent *event)
{
    if ((event->type() == QEvent::HoverEnter) || (event->type() == QEvent::HoverLeave))
        update();
    return QAbstractButton::event(event);
}

void SidebarButton::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    SidebarItemDelegate::paintRow(&painter, rect(), icon(), text(), ((m_count > 0) ? QString::number(m_count) : QString())
            , ((isChecked() && m_isHighlightedWhenChecked) || isDown()), (isEnabled() && underMouse()), hasKeyboardFocus(this), layoutDirection());
}

QSize SidebarSectionButton::sizeHint() const
{
    const QFontMetrics metrics {Design::font(TextStyle::Caption)};
    return {(metrics.horizontalAdvance(text()) + Design::Size::ICON + (3 * PADDING)), qMax(Design::Size::CONTROL, (metrics.height() + 8))};
}

QSize SidebarSectionButton::minimumSizeHint() const
{
    return {Design::Size::CONTROL, sizeHint().height()};
}

bool SidebarSectionButton::hitButton(const QPoint &pos) const
{
    return rect().contains(pos);
}

void SidebarSectionButton::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);

    if (underMouse())
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(Design::color(Token::BgRaised));
        painter.drawRoundedRect(rect(), Design::Size::RADIUS_CONTROL, Design::Size::RADIUS_CONTROL);
    }
    if (hasKeyboardFocus(this))
        DesignStyle::drawFocusRing(&painter, QRectF(rect()).adjusted(1, 1, -1, -1), Design::Size::RADIUS_CONTROL);

    const QRect content = rect().adjusted(PADDING, 0, -PADDING, 0);
    const QRect arrowRect {(content.right() - Design::Size::ICON + 1), ((height() - Design::Size::ICON) / 2), Design::Size::ICON, Design::Size::ICON};
    const QRect textRect = content.adjusted(0, 0, -(Design::Size::ICON + PADDING), 0);

    painter.setFont(Design::font(TextStyle::Caption));
    painter.setPen(Design::color(Token::TextSecondary));
    const QString label = painter.fontMetrics().elidedText(text(), Qt::ElideRight, textRect.width());
    painter.drawText(style()->visualRect(layoutDirection(), content, textRect)
            , static_cast<int>(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft) | Qt::AlignVCenter), label);

    const QString closedIcon = (layoutDirection() == Qt::LeftToRight) ? u"chevron-right"_s : u"chevron-left"_s;
    Design::paintIcon(&painter, style()->visualRect(layoutDirection(), content, arrowRect), (isChecked() ? u"chevron-down"_s : closedIcon), Design::color(Token::TextSecondary));
}

AppMenuButton::AppMenuButton(QWidget *parent)
    : QAbstractButton(parent)
{
    setText(u"qBittorrent"_s);
    setIcon(QIcon(u":/icons/qbittorrent-tray.svg"_s));
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(this, &QAbstractButton::pressed, this, &AppMenuButton::showMenu);
}

void AppMenuButton::setMenu(QMenu *menu)
{
    m_menu = menu;
    setAccessibleName(tr("Application menu"));
}

void AppMenuButton::showMenu()
{
    if (!m_menu)
        return;

    m_menu->setLayoutDirection(layoutDirection());
    QPoint position = mapToGlobal(QPoint(0, (height() + 4)));
    if (isRightToLeft())
        position.rx() += width() - m_menu->sizeHint().width();
    m_menu->exec(position);
    setDown(false);
}

QSize AppMenuButton::sizeHint() const
{
    const int textWidth = QFontMetrics(Design::font(TextStyle::Section)).horizontalAdvance(text());
    return {(PADDING + LOGO_SIZE + PADDING + textWidth + PADDING + Design::Size::ICON + PADDING), Design::Size::CONTROL};
}

void AppMenuButton::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Down) || (event->key() == Qt::Key_Return) || (event->key() == Qt::Key_Enter))
    {
        showMenu();
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

void AppMenuButton::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);

    if (m_menu && (isDown() || underMouse()))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(Design::color(isDown() ? Token::BgNavSelected : Token::BgRaised));
        painter.drawRoundedRect(rect(), Design::Size::RADIUS_CONTROL, Design::Size::RADIUS_CONTROL);
    }
    if (hasKeyboardFocus(this))
        DesignStyle::drawFocusRing(&painter, QRectF(rect()).adjusted(1, 1, -1, -1), Design::Size::RADIUS_CONTROL);

    const auto place = [this](const QRect &rect) { return style()->visualRect(layoutDirection(), this->rect(), rect); };
    icon().paint(&painter, place({PADDING, ((height() - LOGO_SIZE) / 2), LOGO_SIZE, LOGO_SIZE}));

    painter.setFont(Design::font(TextStyle::Section));
    painter.setPen(Design::color(Token::TextPrimary));
    const int textLeft = PADDING + LOGO_SIZE + PADDING;
    const int textWidth = painter.fontMetrics().horizontalAdvance(text());
    painter.drawText(place({textLeft, 0, (textWidth + 1), height()}), Qt::AlignCenter, text());

    if (m_menu)
    {
        const QRect arrowRect {(textLeft + textWidth + PADDING), ((height() - Design::Size::ICON) / 2), Design::Size::ICON, Design::Size::ICON};
        Design::paintIcon(&painter, place(arrowRect), u"chevron-down"_s, Design::color(Token::TextSecondary));
    }
}

NavigationSidebar::NavigationSidebar(QWidget *parent)
    : QWidget(parent)
    , m_appMenuButton {new AppMenuButton(this)}
    , m_connectionButton {new SidebarButton(u"globe"_s, tr("Online"), this)}
    , m_optionsButton {new SidebarButton(u"settings"_s, tr("Options"), this)}
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(PADDING, PADDING, PADDING, PADDING);
    layout->setSpacing(0);

    m_navigation = new QWidget;
    auto *navigationLayout = new QVBoxLayout(m_navigation);
    navigationLayout->setContentsMargins(0, 0, 0, 0);
    navigationLayout->setSpacing(12);
    navigationLayout->addWidget(m_appMenuButton, 0, Qt::AlignLeft);
    m_pagesLayout = new QVBoxLayout;
    m_pagesLayout->setSpacing(2);
    navigationLayout->addLayout(m_pagesLayout);
    layout->addWidget(m_navigation);

    auto *contentArea = new QWidget;
    contentArea->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    m_contentLayout = new QVBoxLayout(contentArea);
    m_contentLayout->setContentsMargins(0, 12, 0, 12);
    layout->addWidget(contentArea, 1);

    layout->addWidget(m_connectionButton);
    layout->addSpacing(2);
    layout->addWidget(m_optionsButton);
}

AppMenuButton *NavigationSidebar::appMenuButton() const
{
    return m_appMenuButton;
}

SidebarButton *NavigationSidebar::connectionButton() const
{
    return m_connectionButton;
}

SidebarButton *NavigationSidebar::optionsButton() const
{
    return m_optionsButton;
}

SidebarButton *NavigationSidebar::addPage(const QString &iconName, const QString &text)
{
    auto *button = new SidebarButton(iconName, text, this);
    m_pagesLayout->addWidget(button);
    return button;
}

void NavigationSidebar::setPageContent(QWidget *widget)
{
    if (widget == m_pageContent)
        return;

    if (m_pageContent)
        m_pageContent->hide();

    m_pageContent = widget;
    if (widget)
    {
        if (m_contentLayout->indexOf(widget) < 0)
            m_contentLayout->addWidget(widget);
        widget->show();
    }
}

void NavigationSidebar::setNavigationVisible(const bool value)
{
    m_navigation->setVisible(value);
    m_optionsButton->setVisible(value);
    m_contentLayout->setContentsMargins(0, (value ? 12 : 0), 0, 12);
}

void NavigationSidebar::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.fillRect(rect(), Design::color(Token::BgApp));
}
