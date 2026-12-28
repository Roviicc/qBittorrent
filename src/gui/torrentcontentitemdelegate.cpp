/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include "torrentcontentitemdelegate.h"

#include <QtVersionChecks>
#include <QApplication>
#include <QComboBox>
#include <QHelpEvent>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QStyle>
#include <QToolTip>

#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "gui/design/compactrow.h"
#include "gui/design/designicons.h"
#include "gui/design/designstyle.h"
#include "gui/torrentcontentmodel.h"
#include "gui/torrentcontentwidget.h"

using Design::Token;

namespace
{
    const int ROW_PADDING = 8;
    const int SPACING = 8;
    const int PRIORITY_SPACING = 4;

    struct Parts
    {
        QRect checkBox;
        QRect icon;
        QRect text;
        QRect priority;
    };

    Design::CompactRow compactRow(const QModelIndex &index)
    {
        const QString size = index.siblingAtColumn(TorrentContentModelItem::COL_SIZE).data().toString();
        const QString progress = index.siblingAtColumn(TorrentContentModelItem::COL_PROGRESS).data().toString();
        QStringList details {size, progress};
        details.removeAll(QString());
        return {.title = index.data().toString(), .titleStyle = Design::TextStyle::Body, .lines = {{details.join(u", ")}}};
    }

    Parts partsOf(const QStyleOptionViewItem &option, const QModelIndex &index)
    {
        const int iconSize = Design::Size::ICON;
        const QRect rect = option.rect.adjusted(ROW_PADDING, 0, -ROW_PADDING, 0);
        const int iconTop = rect.top() + ((rect.height() - iconSize) / 2);
        const QString priority = index.siblingAtColumn(TorrentContentModelItem::COL_PRIO).data().toString();
        const int priorityWidth = QFontMetrics(Design::font(Design::TextStyle::Body)).horizontalAdvance(priority) + PRIORITY_SPACING + iconSize;

        const QRect checkBox {rect.left(), iconTop, iconSize, iconSize};
        const QRect icon {(checkBox.right() + 1 + SPACING), iconTop, iconSize, iconSize};
        const QRect priorityRect {(rect.right() + 1 - priorityWidth), (rect.top() + ((rect.height() - Design::Size::CONTROL) / 2)), priorityWidth, Design::Size::CONTROL};
        const int textLeft = icon.right() + 1 + SPACING;
        const QRect text {textLeft, rect.top(), (priorityRect.left() - SPACING - textLeft), rect.height()};

        const auto place = [&option](const QRect &logicalRect) { return QStyle::visualRect(option.direction, option.rect, logicalRect); };
        return {place(checkBox), place(icon), place(text), place(priorityRect)};
    }
}

TorrentContentItemDelegate::TorrentContentItemDelegate(TorrentContentWidget *view)
    : QStyledItemDelegate(view)
    , m_view {view}
{
}

void TorrentContentItemDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    auto *combobox = static_cast<QComboBox *>(editor);
    // Set combobox index
    const int priority = index.data(TorrentContentModel::UnderlyingDataRole).toInt();
    switch (static_cast<BitTorrent::DownloadPriority>(priority))
    {
    case BitTorrent::DownloadPriority::Ignored:
        combobox->setCurrentIndex(0);
        break;
    case BitTorrent::DownloadPriority::High:
        combobox->setCurrentIndex(2);
        break;
    case BitTorrent::DownloadPriority::Maximum:
        combobox->setCurrentIndex(3);
        break;
    case BitTorrent::DownloadPriority::Mixed:
        combobox->setCurrentIndex(4);
        break;
    default:
        combobox->setCurrentIndex(1);
        break;
    }
}

QWidget *TorrentContentItemDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const
{
    if (index.column() != TorrentContentModelItem::COL_PRIO)
        return nullptr;

    auto *editor = new QComboBox(parent);
    editor->setAutoFillBackground(true);
    editor->setFocusPolicy(Qt::StrongFocus);
    editor->addItem(tr("Do not download", "Do not download (priority)"));
    editor->addItem(tr("Normal", "Normal (priority)"));
    editor->addItem(tr("High", "High (priority)"));
    editor->addItem(tr("Maximum", "Maximum (priority)"));

    // add Mixed priority item to the new combobox only for those items with Mixed priority
    const auto priority = static_cast<BitTorrent::DownloadPriority>(index.data(TorrentContentModel::UnderlyingDataRole).toInt());
    if (priority == BitTorrent::DownloadPriority::Mixed)
    {
        editor->addItem(tr("Mixed", "Mixed (priorities)"));
    }

    connect(editor, &QComboBox::currentIndexChanged, this, [this, editor]()
    {
        emit const_cast<TorrentContentItemDelegate *>(this)->commitData(editor);
    });

    return editor;
}

void TorrentContentItemDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    const auto *combobox = static_cast<QComboBox *>(editor);

    BitTorrent::DownloadPriority prio = BitTorrent::DownloadPriority::Normal; // NORMAL
    switch (combobox->currentIndex())
    {
    case 0:
        prio = BitTorrent::DownloadPriority::Ignored; // IGNORED
        break;
    case 2:
        prio = BitTorrent::DownloadPriority::High; // HIGH
        break;
    case 3:
        prio = BitTorrent::DownloadPriority::Maximum; // MAX
        break;
    case 4:
        prio = BitTorrent::DownloadPriority::Mixed; // MIXED
        break;
    }

    const int newPriority = static_cast<int>(prio);
    const int previousPriority = index.data(TorrentContentModel::UnderlyingDataRole).toInt();

    if (newPriority != previousPriority)
    {
        model->setData(index, newPriority);
    }
}

void TorrentContentItemDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const
{
    editor->setGeometry(option.rect);
}

void TorrentContentItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (m_view->isCompact())
    {
        paintCompact(painter, option, index);
        return;
    }

    switch (index.column())
    {
    case TorrentContentModelItem::COL_PROGRESS:
        {
            const int progress = static_cast<int>(index.data(TorrentContentModel::UnderlyingDataRole).toReal());
            const int priority = index.sibling(index.row(), TorrentContentModelItem::COL_PRIO).data(TorrentContentModel::UnderlyingDataRole).toInt();
            const bool isEnabled = static_cast<BitTorrent::DownloadPriority>(priority) != BitTorrent::DownloadPriority::Ignored;

            QStyleOptionViewItem customOption {option};
            customOption.state.setFlag(QStyle::State_Enabled, isEnabled);

            m_progressBarPainter.paint(painter, customOption, index.data().toString(), progress);
        }
        break;
#if defined(Q_OS_MACOS) && (QT_VERSION < QT_VERSION_CHECK(6, 12, 1))
    case TorrentContentModelItem::COL_NAME:
        {
            // Workaround for QTBUG-150017: with Liquid Glass (macOS 26+), the macOS style draws
            // the item check indicator at a wrong position unless its rect starts at the painter
            // origin, so the check boxes end up clipped away and become invisible.
            // Translate the painter so that the check indicator is located at the origin.
            QStyleOptionViewItem customOption {option};
            initStyleOption(&customOption, index);

            const QWidget *widget = customOption.widget;
            const QStyle *style = widget ? widget->style() : QApplication::style();
            const QPoint offset = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &customOption, widget).topLeft();
            customOption.rect.translate(-offset);

            painter->save();
            painter->translate(offset);
            style->drawControl(QStyle::CE_ItemViewItem, &customOption, painter, widget);
            painter->restore();
        }
        break;
#endif
    case TorrentContentModelItem::COL_PRIO:
        {
            // The arrow shows that the priority can be changed here
            const int arrowWidth = Design::Size::ICON + PRIORITY_SPACING;
            QStyleOptionViewItem background {option};
            initStyleOption(&background, index);
            background.text.clear();
            const QWidget *widget = option.widget;
            const QStyle *style = widget ? widget->style() : QApplication::style();
            style->drawControl(QStyle::CE_ItemViewItem, &background, painter, widget);

            QStyleOptionViewItem textOption {option};
            const QRect textRect = option.rect.adjusted(0, 0, -arrowWidth, 0);
            const QRect iconRect {(option.rect.right() + 1 - arrowWidth), (option.rect.top() + ((option.rect.height() - Design::Size::ICON) / 2))
                    , Design::Size::ICON, Design::Size::ICON};
            initStyleOption(&textOption, index);
            painter->save();
            painter->setFont(textOption.font);
            painter->setPen(option.palette.color((option.state.testFlag(QStyle::State_Enabled) ? QPalette::Active : QPalette::Disabled), QPalette::Text));
            const QRect visualText = QStyle::visualRect(option.direction, option.rect, textRect.adjusted(4, 0, 0, 0));
            painter->drawText(visualText, static_cast<int>(QStyle::visualAlignment(option.direction, Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextSingleLine)
                    , painter->fontMetrics().elidedText(index.data().toString(), Qt::ElideRight, visualText.width()));
            painter->restore();
            Design::paintIcon(painter, QStyle::visualRect(option.direction, option.rect, iconRect), u"chevron-up-down"_s, Design::color(Token::TextSecondary));
        }
        break;
    default:
        QStyledItemDelegate::paint(painter, option, index);
        break;
    }
}

void TorrentContentItemDelegate::paintCompact(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const Parts parts = partsOf(option, index);
    Design::paintCompactRowBackground(painter, option);
    DesignStyle::drawCheckIndicator(painter, parts.checkBox, static_cast<Qt::CheckState>(index.data(Qt::CheckStateRole).toInt()), true);
    const bool isClosedFolder = !Design::usesPalette() && index.model()->hasChildren(index) && !m_view->isExpanded(index);
    if (isClosedFolder)
        Design::paintIcon(painter, parts.icon, u"folder"_s, Design::color(Token::TextSecondary));
    else
        index.data(Qt::DecorationRole).value<QIcon>().paint(painter, parts.icon);
    Design::paintCompactRow(painter, option, compactRow(index), parts.text);

    const int iconSize = Design::Size::ICON;
    const auto place = [&](const QRect &logicalRect) { return QStyle::visualRect(option.direction, parts.priority, logicalRect); };
    painter->save();
    painter->setFont(Design::font(Design::TextStyle::Body));
    painter->setPen(option.palette.color((option.state.testFlag(QStyle::State_Enabled) ? QPalette::Active : QPalette::Disabled), QPalette::Text));
    painter->drawText(place(parts.priority.adjusted(0, 0, -(iconSize + PRIORITY_SPACING), 0)), (Qt::AlignCenter | Qt::TextSingleLine)
            , index.siblingAtColumn(TorrentContentModelItem::COL_PRIO).data().toString());
    painter->restore();
    const QRect arrowRect {(parts.priority.right() + 1 - iconSize), (parts.priority.top() + ((parts.priority.height() - iconSize) / 2)), iconSize, iconSize};
    Design::paintIcon(painter, place(arrowRect), u"chevron-up-down"_s, Design::color(Token::TextSecondary));
}

QSize TorrentContentItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!m_view->isCompact())
        return QStyledItemDelegate::sizeHint(option, index);

    // All files have the same height, so torrents with many files open fast
    const Design::CompactRow row {.title = {}, .titleStyle = Design::TextStyle::Body, .lines = {{}}};
    return {0, Design::compactRowHeight(row, 0)};
}

bool TorrentContentItemDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (!m_view->isCompact())
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    if ((event->type() != QEvent::MouseButtonRelease) && (event->type() != QEvent::MouseButtonDblClick))
        return false;

    const auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() != Qt::LeftButton)
        return false;

    const QPoint pos = mouseEvent->position().toPoint();
    const Parts parts = partsOf(option, index);
    const bool isDoubleClick = (event->type() == QEvent::MouseButtonDblClick);

    // The areas are larger than the icons, so they are easy to hit
    if (parts.checkBox.adjusted(-4, -8, 4, 8).contains(pos))
    {
        if (isDoubleClick)
            return true;

        const bool isChecked = (static_cast<Qt::CheckState>(index.data(Qt::CheckStateRole).toInt()) == Qt::Checked);
        return model->setData(index, (isChecked ? Qt::Unchecked : Qt::Checked), Qt::CheckStateRole);
    }

    if (model->hasChildren(index) && parts.icon.adjusted(-4, -8, 4, 8).contains(pos))
    {
        if (!isDoubleClick)
            m_view->setExpanded(index, !m_view->isExpanded(index));
        return true;
    }

    if (parts.priority.contains(pos))
    {
        if (!isDoubleClick)
            emit priorityMenuRequested(index, m_view->viewport()->mapToGlobal(QPoint(parts.priority.left(), (parts.priority.bottom() + 1))));
        return true;
    }

    return false;
}

bool TorrentContentItemDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (!m_view->isCompact() || !index.isValid() || (event->type() != QEvent::ToolTip))
        return QStyledItemDelegate::helpEvent(event, view, option, index);

    QToolTip::showText(event->globalPos(), Design::compactRowDetails(index), view);
    return true;
}
