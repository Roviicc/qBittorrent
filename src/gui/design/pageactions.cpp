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

#include "pageactions.h"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QPixmap>
#include <QPushButton>

#include "base/global.h"
#include "designicons.h"
#include "designtokens.h"

namespace
{
    const int SPACING = 8;

    // Keeps the place of the check mark, so the buttons do not move
    QIcon emptyIcon()
    {
        QPixmap pixmap {Design::Size::ICON, Design::Size::ICON};
        pixmap.fill(Qt::transparent);
        return QIcon(pixmap);
    }
}

PageActions::PageActions(QWidget *parent)
    : QWidget(parent)
    , m_layout {new QHBoxLayout(this)}
    , m_moreButton {new QPushButton(this)}
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(SPACING);
    m_layout->setSizeConstraint(QLayout::SetNoConstraint);
    m_layout->addStretch(1);

    m_moreButton->setProperty("kind", u"ghost"_s);
    m_moreButton->setIcon(Design::icon(u"more"_s, Design::Token::TextPrimary));
    m_moreButton->setToolTip(tr("More"));
    m_moreButton->setAccessibleName(tr("More"));
    m_moreButton->setFixedWidth(Design::Size::CONTROL);
    m_moreButton->hide();
    m_layout->addWidget(m_moreButton);
    connect(m_moreButton, &QPushButton::clicked, this, &PageActions::showMenu);
}

void PageActions::addWidget(QWidget *widget, const int stretch)
{
    m_widgets.append(widget);
    // A widget that takes the free space needs no space before it
    if (stretch > 0)
        m_layout->setStretch(0, 0);
    m_layout->insertWidget((m_layout->count() - 1 - m_items.size()), widget, stretch);
    updateGeometry();
}

QPushButton *PageActions::addActionButton(QAction *action, const QString &iconName, const QString &kind)
{
    auto *button = new QPushButton(this);
    button->setProperty("kind", (action->isCheckable() ? u"toggle"_s : kind));
    connect(button, &QPushButton::clicked, action, &QAction::trigger);

    const auto update = [this, action, button, iconName, kind]
    {
        const auto token = (kind == u"primary") ? Design::Token::TextOnFill : Design::Token::TextPrimary;
        button->setText(action->iconText());
        button->setEnabled(action->isEnabled());
        if (action->isCheckable())
        {
            button->setCheckable(true);
            button->setChecked(action->isChecked());
            button->setIcon(action->isChecked() ? Design::icon(u"check"_s, token) : emptyIcon());
        }
        else if (!iconName.isEmpty())
        {
            button->setIcon(Design::icon(iconName, token));
        }
        updateItems();
    };
    m_layout->addWidget(button);
    m_items.append({action, button});
    update();
    connect(action, &QAction::changed, button, update);

    updateGeometry();
    return button;
}

void PageActions::setActionsVisible(const QList<QAction *> &actions, const bool visible)
{
    for (Item &item : m_items)
    {
        if (actions.contains(item.action))
            item.isHidden = !visible;
    }
    updateItems();
}

bool PageActions::Item::isVisible() const
{
    return !isHidden && action->isVisible();
}

QSize PageActions::sizeHint() const
{
    return {widthOf(0), Design::Size::CONTROL};
}

QSize PageActions::minimumSizeHint() const
{
    return {widthOf(m_items.size() - 1), Design::Size::CONTROL};
}

bool PageActions::event(QEvent *event)
{
    if ((event->type() == QEvent::LayoutRequest) || (event->type() == QEvent::Show))
        updateItems();
    return QWidget::event(event);
}

void PageActions::resizeEvent(QResizeEvent *event)
{
    updateItems();
    QWidget::resizeEvent(event);
}

int PageActions::widthOf(const qsizetype firstAction) const
{
    int width = 0;
    for (const QWidget *widget : m_widgets)
    {
        if (!widget->isHidden())
            width += qMax(widget->minimumWidth(), widget->minimumSizeHint().width()) + SPACING;
    }

    bool hasMenu = false;
    for (qsizetype i = 0; i < m_items.size(); ++i)
    {
        if (!m_items.at(i).isVisible())
            continue;

        if (i >= firstAction)
            width += m_items.at(i).button->sizeHint().width() + SPACING;
        else
            hasMenu = true;
    }
    if (hasMenu)
        width += Design::Size::CONTROL + SPACING;

    return qMax(0, (width - SPACING));
}

void PageActions::updateItems()
{
    // The last action is the main one, so it always stays
    m_firstVisible = 0;
    while ((m_firstVisible < (m_items.size() - 1)) && (widthOf(m_firstVisible) > width()))
        ++m_firstVisible;

    bool hasMenu = false;
    for (qsizetype i = 0; i < m_items.size(); ++i)
    {
        const Item &item = m_items.at(i);
        item.button->setVisible((i >= m_firstVisible) && item.isVisible());
        hasMenu = hasMenu || ((i < m_firstVisible) && item.isVisible());
    }
    m_moreButton->setVisible(hasMenu);
}

void PageActions::showMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (qsizetype i = 0; i < m_firstVisible; ++i)
    {
        if (m_items.at(i).isVisible())
            menu->addAction(m_items.at(i).action);
    }
    menu->popup(m_moreButton->mapToGlobal(QPoint(0, (m_moreButton->height() + 4))));
}
