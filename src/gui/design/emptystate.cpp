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


#include "emptystate.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include "base/global.h"
#include "designicons.h"
#include "designtokens.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int ICON_SIZE = 24;
    const int TEXT_WIDTH = 360;
}

EmptyState::EmptyState(const QString &iconName, QWidget *parent)
    : QWidget(parent)
    , m_iconName {iconName}
{
    m_iconArea = new QWidget(this);
    m_iconArea->setFixedSize(ICON_SIZE, ICON_SIZE);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setFont(Design::font(TextStyle::DialogTitle));
    m_titleLabel->setAlignment(Qt::AlignCenter);
    m_titleLabel->setWordWrap(true);

    m_textLabel = new QLabel(this);
    m_textLabel->setTextFormat(Qt::PlainText);
    m_textLabel->setFont(Design::font(TextStyle::Body));
    m_textLabel->setForegroundRole(QPalette::PlaceholderText);
    m_textLabel->setAlignment(Qt::AlignCenter);
    m_textLabel->setWordWrap(true);
    m_textLabel->setFixedWidth(TEXT_WIDTH);
    m_textLabel->hide();

    m_buttonsLayout = new QHBoxLayout;
    m_buttonsLayout->setSpacing(8);
    m_buttonsLayout->addStretch();
    m_buttonsLayout->addStretch();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(8);
    layout->addStretch();
    layout->addWidget(m_iconArea, 0, Qt::AlignHCenter);
    layout->addWidget(m_titleLabel);
    layout->addWidget(m_textLabel, 0, Qt::AlignHCenter);
    layout->addSpacing(8);
    layout->addLayout(m_buttonsLayout);
    layout->addStretch();
}

void EmptyState::setIcon(const QString &iconName)
{
    m_iconName = iconName;
    update();
}

void EmptyState::setTitle(const QString &title)
{
    m_titleLabel->setText(title);
}

void EmptyState::setText(const QString &text)
{
    m_textLabel->setText(text);
    m_textLabel->setMinimumHeight(m_textLabel->heightForWidth(TEXT_WIDTH));
    m_textLabel->setVisible(!text.isEmpty());
}

QPushButton *EmptyState::addButton(const QString &iconName, const QString &text, const bool isPrimary)
{
    auto *button = new QPushButton(text, this);
    if (!iconName.isEmpty())
        button->setIcon(Design::icon(iconName, (isPrimary ? Token::TextOnFill : Token::TextPrimary)));
    if (isPrimary)
        button->setProperty("kind", u"primary"_s);
    m_buttonsLayout->insertWidget((m_buttonsLayout->count() - 1), button);
    return button;
}

void EmptyState::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    Design::paintIcon(&painter, m_iconArea->geometry(), m_iconName, Design::color(Token::TextSecondary));
}
