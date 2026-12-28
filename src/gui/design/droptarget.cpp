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

#include "droptarget.h"

#include <chrono>

#include <QApplication>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QPainter>
#include <QStyle>

#include "base/global.h"
#include "base/utils/misc.h"
#include "designicons.h"
#include "designtokens.h"

using namespace std::chrono_literals;

using Design::Token;

namespace
{
    const int MARGIN = 16;
    const int ICON_SIZE = 24;
    const int ICON_SPACING = 8;
    const int TEXT_SPACING = 4;
}

DropTarget::DropTarget(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);
    hide();

    // The drag leaves one widget before it enters the next one
    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(50ms);
    connect(&m_hideTimer, &QTimer::timeout, this, &QWidget::hide);
}

void DropTarget::handleDragEnter(QDropEvent *event)
{
    // Something that is moved inside of the application, or a dialog is open
    if (event->source() || QApplication::activeModalWidget())
        return;

    readData(event->mimeData());
    if (m_torrentSources.isEmpty() && m_contentPath.isEmpty())
        return;

    event->setDropAction(Qt::CopyAction);
    event->accept();

    m_hideTimer.stop();
    setActiveSide(m_torrentSources.isEmpty() ? Side::CreateTorrent : Side::AddTorrent);
    setGeometry(parentWidget()->rect());
    show();
    raise();
}

void DropTarget::handleDragLeave()
{
    m_hideTimer.start();
}

void DropTarget::handleDrop(QDropEvent *event)
{
    finish(event, m_activeSide);
}

void DropTarget::dragEnterEvent(QDragEnterEvent *event)
{
    handleDragEnter(event);
}

void DropTarget::dragMoveEvent(QDragMoveEvent *event)
{
    m_hideTimer.stop();
    setActiveSide(sideAt(event->position().toPoint()));
    event->setDropAction(Qt::CopyAction);
    event->accept();
}

void DropTarget::dragLeaveEvent([[maybe_unused]] QDragLeaveEvent *event)
{
    handleDragLeave();
}

void DropTarget::dropEvent(QDropEvent *event)
{
    finish(event, sideAt(event->position().toPoint()));
}

void DropTarget::readData(const QMimeData *data)
{
    m_torrentSources.clear();
    m_contentPath = {};

    QStringList sources;
    if (data->hasUrls())
    {
        for (const QUrl &url : asConst(data->urls()))
        {
            if (!url.isEmpty())
                sources.append(url.isLocalFile() ? url.toLocalFile() : url.toString(QUrl::EncodeSpaces));  // otherwise it will decode spaces
        }
    }
    else if (data->hasText())
    {
        for (const QString &line : asConst(data->text().split(u'\n', Qt::SkipEmptyParts)))
        {
            const QString source = line.trimmed();
            const QUrl url {source};
            sources.append(url.isLocalFile() ? url.toLocalFile() : source);
        }
    }

    for (const QString &source : asConst(sources))
    {
        if (Utils::Misc::isTorrentLink(source))
            m_torrentSources.append(source);
        else if (const Path path {source}; m_contentPath.isEmpty() && path.isAbsolute() && path.exists())
            m_contentPath = path;
    }
}

void DropTarget::finish(QDropEvent *event, const Side side)
{
    m_hideTimer.stop();
    hide();
    event->setDropAction(Qt::CopyAction);
    event->accept();

    // The other application waits until the drop is done
    QMetaObject::invokeMethod(this, [this, side, sources = m_torrentSources, path = m_contentPath]
    {
        if (side == Side::AddTorrent)
            emit torrentsDropped(sources);
        else
            emit contentDropped(path);
    }, Qt::QueuedConnection);
}

void DropTarget::setActiveSide(const Side side)
{
    if (m_activeSide == side)
        return;

    m_activeSide = side;
    update();
}

DropTarget::Side DropTarget::sideAt(const QPoint &position) const
{
    // The place matters only when both are possible
    if (m_contentPath.isEmpty())
        return Side::AddTorrent;
    if (m_torrentSources.isEmpty())
        return Side::CreateTorrent;
    const bool isLeft = (position.x() < (width() / 2));
    return (isLeft == (layoutDirection() == Qt::LeftToRight)) ? Side::AddTorrent : Side::CreateTorrent;
}

QRect DropTarget::sideRect(const Side side) const
{
    const int sideWidth = (width() - (3 * MARGIN)) / 2;
    const int left = (side == Side::AddTorrent) ? MARGIN : (width() - MARGIN - sideWidth);
    return QStyle::visualRect(layoutDirection(), rect(), {left, MARGIN, sideWidth, (height() - (2 * MARGIN))});
}

void DropTarget::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), Design::color(Token::BgSurface));

    const auto paintSide = [this, &painter](const Side side, const QString &iconName, const QString &title, const QString &text)
    {
        const bool isActive = (side == m_activeSide);
        const QRect area = sideRect(side);

        QPen pen {Design::color(isActive ? Token::BorderFocus : Token::BorderField), (isActive ? 2.0 : 1.0)};
        pen.setDashPattern({4, 4});
        painter.setPen(pen);
        painter.setBrush(Design::color(isActive ? Token::BgSelected : Token::BgSurface));
        painter.drawRoundedRect(QRectF(area).adjusted(1, 1, -1, -1), 8, 8);

        const int flags = Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap;
        const QRect textArea = area.adjusted(MARGIN, 0, -MARGIN, 0);
        const QFont titleFont = Design::font(Design::TextStyle::DialogTitle);
        const QFont textFont = Design::font(Design::TextStyle::Body);
        const int titleHeight = QFontMetrics(titleFont).boundingRect(textArea, flags, title).height();
        const int textHeight = QFontMetrics(textFont).boundingRect(textArea, flags, text).height();

        int top = area.center().y() - ((ICON_SIZE + ICON_SPACING + titleHeight + TEXT_SPACING + textHeight) / 2);
        Design::paintIcon(&painter, QRect((area.center().x() - (ICON_SIZE / 2)), top, ICON_SIZE, ICON_SIZE), iconName, Design::color(Token::TextPrimary));
        top += ICON_SIZE + ICON_SPACING;
        painter.setPen(Design::color(Token::TextPrimary));
        painter.setFont(titleFont);
        painter.drawText(QRect(textArea.left(), top, textArea.width(), titleHeight), flags, title);
        top += titleHeight + TEXT_SPACING;
        painter.setPen(Design::color(Token::TextSecondary));
        painter.setFont(textFont);
        painter.drawText(QRect(textArea.left(), top, textArea.width(), textHeight), flags, text);
    };

    paintSide(Side::AddTorrent, u"download"_s, tr("Drop here to add a torrent"), tr(".torrent files"));
    paintSide(Side::CreateTorrent, u"plus"_s, tr("Drop here to create a torrent"), tr("Any other file or folder"));
}
