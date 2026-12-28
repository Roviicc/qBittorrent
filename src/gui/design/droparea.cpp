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


#include "droparea.h"

#include <QDragEnterEvent>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/path.h"
#include "designicons.h"
#include "designtokens.h"

using Design::Token;

namespace
{
    const int ICON_SIZE = 24;

    QStringList torrentFiles(const QMimeData *data)
    {
        QStringList paths;
        for (const QUrl &url : asConst(data->urls()))
        {
            const QString path = url.toLocalFile();
            if (Path(path).hasExtension(TORRENT_FILE_EXTENSION))
                paths.append(path);
        }
        return paths;
    }
}

DropArea::DropArea(QWidget *parent)
    : QWidget(parent)
    , m_iconArea {new QWidget(this)}
{
    setAcceptDrops(true);
    m_iconArea->setFixedSize(ICON_SIZE, ICON_SIZE);

    auto *label = new QLabel(tr("Drop .torrent files here"), this);
    label->setAlignment(Qt::AlignCenter);
    auto *button = new QPushButton(tr("Browse..."), this);
    button->setAutoDefault(false);
    connect(button, &QAbstractButton::clicked, this, &DropArea::browseRequested);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(8);
    layout->addWidget(m_iconArea, 0, Qt::AlignHCenter);
    layout->addWidget(label);
    layout->addWidget(button, 0, Qt::AlignHCenter);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void DropArea::setHighlighted(const bool value)
{
    m_isHighlighted = value;
    update();
}

void DropArea::dragEnterEvent(QDragEnterEvent *event)
{
    if (torrentFiles(event->mimeData()).isEmpty())
        return;

    event->acceptProposedAction();
    setHighlighted(true);
}

void DropArea::dragLeaveEvent([[maybe_unused]] QDragLeaveEvent *event)
{
    setHighlighted(false);
}

void DropArea::dropEvent(QDropEvent *event)
{
    setHighlighted(false);
    event->acceptProposedAction();
    emit filesDropped(torrentFiles(event->mimeData()));
}

void DropArea::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    QPen pen {Design::color(m_isHighlighted ? Token::BorderFocus : Token::BorderField), (m_isHighlighted ? 2.0 : 1.0)};
    pen.setDashPattern({4, 4});
    painter.setPen(pen);
    painter.setBrush(m_isHighlighted ? Design::color(Token::BgSelected) : QColor(Qt::transparent));
    painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8);
    Design::paintIcon(&painter, m_iconArea->geometry(), u"download"_s, Design::color(m_isHighlighted ? Token::TextLink : Token::TextSecondary));
}
