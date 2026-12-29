/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2020  Prince Gupta <jagannatharjun11@gmail.com>
 * Copyright (C) 2019  sledgehammer999 <hammered999@gmail.com>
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
#include "loglistview.h"

#include <algorithm>

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QKeyEvent>
#include <QLocale>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTextOption>
#include <QtMath>

#include "base/global.h"
#include "gui/design/designicons.h"
#include "gui/design/designstyle.h"
#include "gui/design/designtokens.h"
#include "logmodel.h"

namespace
{
    const QString SEPARATOR = u" - "_s;
    const int ROW_HEIGHT = 32;
    const int ROW_PADDING = 8;
    const int ROW_SPACING = 12;

    using Design::Token;

    QString logText(const QModelIndex &index)
    {
        return index.data(BaseLogModel::TimeRole).toString()
            + SEPARATOR
            + index.data(BaseLogModel::MessageRole).toString();
    }

    class LogItemDelegate final : public QStyledItemDelegate
    {
    public:
        explicit LogItemDelegate(QAbstractItemView *view)
            : QStyledItemDelegate(view)
            , m_view {view}
        {
        }

    private:
        void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);

            const bool isSelected = option.state.testFlag(QStyle::State_Selected);
            const bool isHovered = option.state.testFlag(QStyle::State_MouseOver);
            if (isSelected || isHovered)
            {
                painter->setPen(Qt::NoPen);
                painter->setBrush(isSelected ? option.palette.color(QPalette::Highlight) : Design::color(Token::BgHover));
                painter->drawRoundedRect(option.rect, Design::Size::RADIUS_CONTROL, Design::Size::RADIUS_CONTROL);
            }
            if (option.state.testFlag(QStyle::State_HasFocus) && option.state.testFlag(QStyle::State_KeyboardFocusChange))
                DesignStyle::drawFocusRing(painter, option.rect, Design::Size::RADIUS_CONTROL);

            const auto visualRect = [&option](const QRect &rect) { return QStyle::visualRect(option.direction, option.rect, rect); };
            const QFont font = Design::font(Design::TextStyle::Body);
            const QFontMetrics fontMetrics {font};
            const int textTop = option.rect.top() + ((ROW_HEIGHT - fontMetrics.height()) / 2);

            // The type of the message is not only shown with a color
            const auto type = static_cast<Log::MsgType>(index.data(BaseLogModel::TypeRole).toInt());
            const QRect iconRect {(option.rect.left() + ROW_PADDING), (option.rect.top() + ((ROW_HEIGHT - Design::Size::ICON) / 2))
                    , Design::Size::ICON, Design::Size::ICON};
            switch (type)
            {
            case Log::CRITICAL:
                Design::paintIcon(painter, visualRect(iconRect), u"error-circle"_s, Design::color(Token::StatusError));
                break;
            case Log::WARNING:
                Design::paintIcon(painter, visualRect(iconRect), u"warning"_s, Design::color(Token::StatusWarning));
                break;
            case Log::INFO:
                Design::paintIcon(painter, visualRect(iconRect), u"info-circle"_s, Design::color(Token::TextLink));
                break;
            default:
                Design::paintIcon(painter, visualRect(iconRect), u"info-circle"_s, Design::color(Token::TextSecondary));
                break;
            }

            painter->setFont(font);
            const auto alignment = static_cast<int>(QStyle::visualAlignment(option.direction, Qt::AlignLeft) | Qt::AlignTop);
            const QRect timeRect {(iconRect.right() + 1 + ROW_SPACING), textTop, timeWidth(fontMetrics), fontMetrics.height()};
            painter->setPen(isSelected ? option.palette.color(QPalette::HighlightedText) : index.data(BaseLogModel::TimeForegroundRole).value<QColor>());
            painter->drawText(visualRect(timeRect), (alignment | Qt::TextSingleLine), index.data(BaseLogModel::TimeRole).toString());

            // Only errors have colored text
            const int messageLeft = timeRect.right() + 1 + ROW_SPACING;
            const QRect messageRect {messageLeft, textTop, (option.rect.right() + 1 - ROW_PADDING - messageLeft), (option.rect.bottom() + 1 - textTop)};
            const bool isColored = (type == Log::CRITICAL);
            painter->setPen(isColored ? index.data(BaseLogModel::MessageForegroundRole).value<QColor>()
                    : option.palette.color(isSelected ? QPalette::HighlightedText : QPalette::Text));
            QTextOption textOption {QStyle::visualAlignment(option.direction, Qt::AlignLeft) | Qt::AlignTop};
            textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            painter->drawText(QRectF(visualRect(messageRect)), index.data(BaseLogModel::MessageRole).toString(), textOption);

            painter->restore();
        }

        QSize sizeHint([[maybe_unused]] const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            const QFontMetrics fontMetrics {Design::font(Design::TextStyle::Body)};
            const int width = m_view->viewport()->width();
            const int messageWidth = qMax(80, (width - (2 * ROW_PADDING) - Design::Size::ICON - (2 * ROW_SPACING) - timeWidth(fontMetrics)));
            const QString message = index.data(BaseLogModel::MessageRole).toString();

            // Most messages have one line, so the slower calculation is rarely needed
            int height = fontMetrics.height();
            if (message.contains(u'\n') || (fontMetrics.horizontalAdvance(message) >= messageWidth))
                height = textHeight(message, messageWidth);
            return {width, (ROW_HEIGHT + height - fontMetrics.height())};
        }

        static int textHeight(QString text, const int width)
        {
            text.replace(u'\n', QChar::LineSeparator);
            QTextLayout layout {text, Design::font(Design::TextStyle::Body)};
            QTextOption textOption;
            textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            layout.setTextOption(textOption);

            qreal height = 0;
            layout.beginLayout();
            while (true)
            {
                QTextLine line = layout.createLine();
                if (!line.isValid())
                    break;
                line.setLineWidth(width);
                height += line.height();
            }
            layout.endLayout();
            return qCeil(height);
        }

        int timeWidth(const QFontMetrics &fontMetrics) const
        {
            if (m_timeWidth <= 0)
            {
                // One of the longest texts that a time can have
                const QDateTime sample {QDate(2026, 12, 28), QTime(22, 58)};
                m_timeWidth = fontMetrics.horizontalAdvance(QLocale::system().toString(sample, QLocale::ShortFormat)) + 8;
            }
            return m_timeWidth;
        }

        QAbstractItemView *m_view = nullptr;
        mutable int m_timeWidth = 0;
    };
}

LogListView::LogListView(QWidget *parent)
    : QListView(parent)
{
    setFrameShape(QFrame::NoFrame);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setResizeMode(QListView::Adjust);
    setMouseTracking(true);
    setItemDelegate(new LogItemDelegate(this));

#ifdef Q_OS_MACOS
    setAttribute(Qt::WA_MacShowFocusRect, false);
#endif
}

void LogListView::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Copy))
        copySelection();
    else
        QListView::keyPressEvent(event);
}

void LogListView::copySelection() const
{
    QModelIndexList selectedIndexes = selectionModel()->selectedRows();
    std::ranges::sort(selectedIndexes);

    QStringList list;
    list.reserve(selectedIndexes.size());
    for (const QModelIndex &index : asConst(selectedIndexes))
        list.append(logText(index));
    QApplication::clipboard()->setText(list.join(u'\n'));
}

void LogListView::copyAll() const
{
    QStringList list;
    list.reserve(model()->rowCount());
    for (int i = 0; i < model()->rowCount(); ++i)
        list.append(logText(model()->index(i, 0)));
    QApplication::clipboard()->setText(list.join(u'\n'));
}
