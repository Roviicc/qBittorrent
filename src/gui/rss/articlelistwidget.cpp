/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2017-2024  Vladimir Golovnev <glassez@yandex.ru>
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

#include "articlelistwidget.h"

#include <QDateTime>
#include <QListWidgetItem>
#include <QLocale>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTextOption>
#include <QtMath>

#include "base/global.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_feed.h"
#include "base/rss/rss_item.h"
#include "gui/design/designstyle.h"
#include "gui/design/designtokens.h"
#include "gui/uithememanager.h"

namespace
{
    using Design::TextStyle;
    using Design::Token;

    const int PADDING_LEFT = 28;
    const int PADDING_RIGHT = 12;
    const int PADDING_VERTICAL = 8;
    const int DOT_LEFT = 12;
    const int DOT_SIZE = 8;
    const int TITLE_LINE_HEIGHT = 20;
    const int CAPTION_HEIGHT = 18;
    const int TITLE_LINES_MAX = 3;
    const int TEXT_WIDTH_MIN = 40;

    // A row has the title, which can have several lines, and below it the feed and the date.
    // An unread article has a dot and a heavier title.
    class ArticleItemDelegate final : public QStyledItemDelegate
    {
    public:
        explicit ArticleItemDelegate(QListWidget *view)
            : QStyledItemDelegate(view)
            , m_view {view}
        {
        }

    private:
        static const RSS::Article *articleOf(const QModelIndex &index)
        {
            return index.data(Qt::UserRole).value<RSS::Article *>();
        }

        static QStringList titleLines(const QString &title, const QFont &font, const int width)
        {
            QTextOption textOption;
            textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            QTextLayout layout {title, font};
            layout.setTextOption(textOption);

            QStringList lines;
            layout.beginLayout();
            while (true)
            {
                QTextLine line = layout.createLine();
                if (!line.isValid())
                    break;
                line.setLineWidth(width);
                if (lines.size() == (TITLE_LINES_MAX - 1))
                {
                    lines.append(QFontMetrics(font).elidedText(title.sliced(line.textStart()), Qt::ElideRight, width));
                    break;
                }
                lines.append(title.sliced(line.textStart(), line.textLength()).trimmed());
            }
            layout.endLayout();
            return lines;
        }

        static int titleLineHeight(const QFont &font)
        {
            return qMax(TITLE_LINE_HEIGHT, QFontMetrics(font).height());
        }

        static int captionHeight()
        {
            return qMax(CAPTION_HEIGHT, QFontMetrics(Design::font(TextStyle::Caption)).height());
        }

        int textWidth() const
        {
            // The space of the scroll bar is always kept free, so the lines are the same with and without it
            const int scrollBarWidth = m_view->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, m_view);
            return qMax(TEXT_WIDTH_MIN, (m_view->width() - scrollBarWidth - PADDING_LEFT - PADDING_RIGHT));
        }

        QSize sizeHint([[maybe_unused]] const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            // The heavier font is a bit wider. It is always used here, so the height does not change after reading.
            const QFont font = Design::font(TextStyle::BodyMedium);
            const auto lineCount = titleLines(index.data(Qt::DisplayRole).toString(), font, textWidth()).size();
            return {m_view->viewport()->width(), static_cast<int>((2 * PADDING_VERTICAL) + (qMax<qsizetype>(1, lineCount) * titleLineHeight(font)) + captionHeight())};
        }

        void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            const RSS::Article *article = articleOf(index);
            if (!article)
                return;

            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);

            const bool isSelected = option.state.testFlag(QStyle::State_Selected);
            if (isSelected || option.state.testFlag(QStyle::State_MouseOver))
            {
                painter->setPen(Qt::NoPen);
                painter->setBrush(Design::color(isSelected ? Token::BgSelected : Token::BgHover));
                painter->drawRoundedRect(option.rect, Design::Size::RADIUS_CONTROL, Design::Size::RADIUS_CONTROL);
            }
            if (option.state.testFlags(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange))
                DesignStyle::drawFocusRing(painter, QRectF(option.rect).adjusted(1, 1, -1, -1), Design::Size::RADIUS_CONTROL);

            const auto place = [&option](const QRect &rect) { return QStyle::visualRect(option.direction, option.rect, rect); };
            const auto alignment = static_cast<int>(QStyle::visualAlignment(option.direction, Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextSingleLine);
            const bool isRead = article->isRead();
            const QFont layoutFont = Design::font(TextStyle::BodyMedium);
            const int lineHeight = titleLineHeight(layoutFont);
            QRect lineRect {(option.rect.left() + PADDING_LEFT), (option.rect.top() + PADDING_VERTICAL)
                    , textWidth(), lineHeight};

            if (!isRead)
            {
                const QRect dotRect {(option.rect.left() + DOT_LEFT), (lineRect.top() + ((lineHeight - DOT_SIZE) / 2)), DOT_SIZE, DOT_SIZE};
                painter->setPen(Qt::NoPen);
                painter->setBrush(Design::color(Token::BgFill));
                painter->drawEllipse(place(dotRect));
            }

            // A theme can have its own colors for the articles
            const QColor themeColor = UIThemeManager::instance()->getColor(isRead ? u"RSS.ReadArticle"_s : u"RSS.UnreadArticle"_s);
            painter->setPen(themeColor.isValid() ? themeColor : Design::color(Token::TextPrimary));
            painter->setFont(isRead ? Design::font(TextStyle::Body) : layoutFont);
            for (const QString &line : asConst(titleLines(index.data(Qt::DisplayRole).toString(), layoutFont, lineRect.width())))
            {
                painter->drawText(place(lineRect), alignment, line);
                lineRect.translate(0, lineHeight);
            }

            const QFont captionFont = Design::font(TextStyle::Caption);
            painter->setFont(captionFont);
            painter->setPen(Design::color(Token::TextSecondary));
            lineRect.setHeight(captionHeight());
            const QString date = article->date().isValid() ? QLocale::system().toString(article->date().toLocalTime().date(), QLocale::ShortFormat) : QString();
            const QString feedName = article->feed()->name();
            // The date is never cut
            const QString separator = date.isEmpty() ? QString() : u", "_s;
            const QFontMetrics captionMetrics {captionFont};
            const int nameWidth = lineRect.width() - captionMetrics.horizontalAdvance(separator + date);
            painter->drawText(place(lineRect), alignment, (captionMetrics.elidedText(feedName, Qt::ElideRight, nameWidth) + separator + date));

            painter->restore();
        }

        QListWidget *m_view = nullptr;
    };
}

ArticleListWidget::ArticleListWidget(QWidget *parent)
    : QListWidget(parent)
{
    setContextMenuPolicy(Qt::CustomContextMenu);
    setFrameShape(QFrame::NoFrame);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setResizeMode(QListView::Adjust);
    setMouseTracking(true);
    setItemDelegate(new ArticleItemDelegate(this));

    checkInvariant();
}

RSS::Article *ArticleListWidget::getRSSArticle(QListWidgetItem *item) const
{
    Q_ASSERT(item);
    return item->data(Qt::UserRole).value<RSS::Article *>();
}

QListWidgetItem *ArticleListWidget::mapRSSArticle(RSS::Article *rssArticle) const
{
    return m_rssArticleToListItemMapping.value(rssArticle);
}

void ArticleListWidget::setRSSItem(RSS::Item *rssItem, bool unreadOnly, const QString &filter)
{
    // Clear the list first
    clear();
    m_rssArticleToListItemMapping.clear();
    if (m_rssItem)
        m_rssItem->disconnect(this);

    m_unreadOnly = unreadOnly;
    m_filter = filter;
    m_rssItem = rssItem;
    if (m_rssItem)
    {
        connect(m_rssItem, &RSS::Item::newArticle, this, &ArticleListWidget::handleArticleAdded);
        connect(m_rssItem, &RSS::Item::articleRead, this, &ArticleListWidget::handleArticleRead);
        connect(m_rssItem, &RSS::Item::articleAboutToBeRemoved, this, &ArticleListWidget::handleArticleAboutToBeRemoved);

        for (auto *article : asConst(rssItem->articles()))
        {
            if (isMatching(article))
            {
                auto *item = createItem(article);
                addItem(item);
                m_rssArticleToListItemMapping.insert(article, item);
            }
        }
    }

    checkInvariant();
    emit countChanged();
}

bool ArticleListWidget::isMatching(const RSS::Article *article) const
{
    return !(m_unreadOnly && article->isRead())
            && (m_filter.isEmpty() || article->title().contains(m_filter, Qt::CaseInsensitive));
}

void ArticleListWidget::handleArticleAdded(RSS::Article *rssArticle)
{
    if (isMatching(rssArticle))
    {
        // The list can have articles of several feeds, so the place depends on the date
        int row = 0;
        while ((row < count()) && RSS::Article::articleDateRecentThan(getRSSArticle(item(row)), rssArticle->date()))
            ++row;

        auto *item = createItem(rssArticle);
        insertItem(row, item);
        m_rssArticleToListItemMapping.insert(rssArticle, item);
    }

    checkInvariant();
    emit countChanged();
}

void ArticleListWidget::handleArticleRead(RSS::Article *rssArticle)
{
    if (const QListWidgetItem *item = mapRSSArticle(rssArticle))
        update(indexFromItem(item));
}

void ArticleListWidget::handleArticleAboutToBeRemoved(RSS::Article *rssArticle)
{
    delete m_rssArticleToListItemMapping.take(rssArticle);
    checkInvariant();
    emit countChanged();
}

void ArticleListWidget::checkInvariant() const
{
    Q_ASSERT(count() == m_rssArticleToListItemMapping.count());
}

QListWidgetItem *ArticleListWidget::createItem(RSS::Article *article) const
{
    Q_ASSERT(article);
    auto *item = new QListWidgetItem;

    item->setData(Qt::DisplayRole, article->title().simplified());
    item->setData(Qt::UserRole, QVariant::fromValue(article));
    return item;
}
