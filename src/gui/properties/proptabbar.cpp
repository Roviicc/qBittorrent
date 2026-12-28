/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2010  Christophe Dumez <chris@qbittorrent.org>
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

#include "proptabbar.h"

#include <QActionGroup>
#include <QButtonGroup>
#include <QMenu>
#include <QPushButton>

#include "base/global.h"
#include "gui/design/designicons.h"

PropTabBar::PropTabBar(QWidget *parent)
    : QHBoxLayout(parent)
    , m_btnGroup {new QButtonGroup(this)}
{
    setSpacing(3);

    const auto addTab = [this, parent](const PropertyTab tab, const QString &text)
    {
        auto *button = new QPushButton(text, parent);
        button->setProperty("kind", u"tab"_s);
        button->setCheckable(true);
        addWidget(button);
        m_btnGroup->addButton(button, tab);
    };
    addTab(MainTab, tr("General"));
    addTab(FilesTab, tr("Content"));
    addTab(TrackersTab, tr("Trackers"));
    addTab(PeersTab, tr("Peers"));
    addTab(SpeedTab, tr("Speed"));

    // HTTP sources are rarely used
    m_moreButton = new QPushButton(parent);
    m_moreButton->setProperty("kind", u"tab"_s);
    m_moreButton->setIcon(Design::icon(u"more"_s));
    m_moreButton->setCheckable(true);
    m_moreButton->setToolTip(tr("More"));
    m_moreButton->setAccessibleName(tr("More"));
    addWidget(m_moreButton);
    addStretch();

    m_moreMenu = new QMenu(m_moreButton);
    QAction *sourcesAction = m_moreMenu->addAction(tr("HTTP Sources"), this, [this] { setCurrentIndex(URLSeedsTab); });
    sourcesAction->setCheckable(true);
    connect(m_moreMenu, &QMenu::aboutToShow, sourcesAction, [this, sourcesAction] { sourcesAction->setChecked(m_currentIndex == URLSeedsTab); });
    connect(m_moreButton, &QPushButton::clicked, this, [this]
    {
        m_moreButton->setChecked(m_currentIndex == URLSeedsTab);
        m_moreMenu->popup(m_moreButton->mapToGlobal(QPoint(0, (m_moreButton->height() + 4))));
    });

    connect(m_btnGroup, &QButtonGroup::idClicked, this, &PropTabBar::setCurrentIndex);
}

int PropTabBar::currentIndex() const
{
    return m_currentIndex;
}

void PropTabBar::setCurrentIndex(int index)
{
    if ((index < MainTab) || (index > SpeedTab))
        index = MainTab;
    if (index == m_currentIndex)
        return;

    m_currentIndex = index;

    const bool isHiddenTab = (index == URLSeedsTab);
    // A group allows no checked button only when it is not exclusive
    m_btnGroup->setExclusive(!isHiddenTab);
    for (QAbstractButton *button : asConst(m_btnGroup->buttons()))
        button->setChecked(m_btnGroup->id(button) == index);
    m_moreButton->setChecked(isHiddenTab);

    emit tabChanged(index);
}
