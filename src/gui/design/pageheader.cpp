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


#include "pageheader.h"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QStackedLayout>
#include <QStyleOption>
#include <QVBoxLayout>

#include "base/global.h"
#include "gui/lineedit.h"
#include "designicons.h"
#include "designtokens.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int FILTER_WIDTH = 240;
    const int FILTER_WIDTH_MIN = 120;
    const int TITLE_WIDTH_MIN = 160;

    QPushButton *createButton(const QString &iconName, const QString &text, QWidget *parent, const QString &kind = u"ghost"_s)
    {
        auto *button = new QPushButton(parent);
        button->setProperty("kind", kind);
        button->setIcon(Design::icon(iconName, ((kind == u"primary") ? Token::TextOnFill : Token::TextPrimary)));
        button->setText(text);
        button->setAccessibleName(text);
        return button;
    }

    // An icon button shows its name in a tooltip
    void setLabelVisible(QPushButton *button, const bool visible)
    {
        const QString text = button->accessibleName();
        button->setText(visible ? text : QString());
        button->setToolTip(visible ? QString() : text);
        if (visible)
        {
            button->setMinimumWidth(0);
            button->setMaximumWidth(QWIDGETSIZE_MAX);
        }
        else
        {
            button->setFixedWidth(Design::Size::CONTROL);
        }
    }

    class OptionRow final : public QAbstractButton
    {
    public:
        OptionRow(QAction *action, QWidget *parent)
            : QAbstractButton(parent)
            , m_action {action}
        {
            setText(action->text());
            setFocusPolicy(Qt::NoFocus);
            setAttribute(Qt::WA_Hover);
            connect(this, &QAbstractButton::clicked, action, &QAction::trigger);
            connect(action, &QAction::changed, this, qOverload<>(&QWidget::update));
        }

        QSize sizeHint() const override
        {
            return {(QFontMetrics(Design::font(TextStyle::BodyMedium)).horizontalAdvance(text()) + Design::Size::ICON + 24), Design::Size::CONTROL};
        }

    private:
        void paintEvent([[maybe_unused]] QPaintEvent *event) override
        {
            QPainter painter {this};
            painter.setRenderHint(QPainter::Antialiasing);
            if (underMouse())
            {
                painter.setPen(Qt::NoPen);
                painter.setBrush(Design::color(Token::BgHover));
                painter.drawRoundedRect(rect(), Design::Size::RADIUS_CONTROL, Design::Size::RADIUS_CONTROL);
            }

            const QRect content = rect().adjusted(8, 0, -8, 0);
            painter.setFont(Design::font(TextStyle::BodyMedium));
            painter.setPen(Design::color(Token::TextPrimary));
            painter.drawText(content, static_cast<int>(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft) | Qt::AlignVCenter), text());
            if (m_action->isChecked())
            {
                const QRect checkRect {(content.right() - Design::Size::ICON + 1), ((height() - Design::Size::ICON) / 2), Design::Size::ICON, Design::Size::ICON};
                Design::paintIcon(&painter, style()->visualRect(layoutDirection(), content, checkRect), u"check"_s, Design::color(Token::TextPrimary));
            }
        }

        QAction *m_action = nullptr;
    };

    // A long title is cut only when the actions of the page need the space
    class TitleLabel final : public QLabel
    {
    public:
        using QLabel::QLabel;

        QSize minimumSizeHint() const override
        {
            const QSize size = QLabel::minimumSizeHint();
            return {qMin(size.width(), TITLE_WIDTH_MIN), size.height()};
        }

    private:
        void paintEvent([[maybe_unused]] QPaintEvent *event) override
        {
            QPainter painter {this};
            painter.setPen(palette().color(foregroundRole()));
            painter.drawText(contentsRect(), static_cast<int>(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft) | Qt::AlignVCenter)
                    , fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
        }
    };

    class SeparatorLine final : public QWidget
    {
    public:
        explicit SeparatorLine(QWidget *parent)
            : QWidget(parent)
        {
            setFixedHeight(9);
        }

    private:
        void paintEvent([[maybe_unused]] QPaintEvent *event) override
        {
            QPainter painter {this};
            painter.fillRect(QRect(0, (height() / 2), width(), 1), Design::color(Token::BorderDefault));
        }
    };
}

FilterOptionsPanel::FilterOptionsPanel(QWidget *parent)
    : QFrame(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(0);
    hide();
}

void FilterOptionsPanel::addTitle(const QString &text)
{
    auto *label = new QLabel(text, this);
    label->setFont(Design::font(TextStyle::Caption));
    label->setForegroundRole(QPalette::PlaceholderText);
    label->setContentsMargins(8, 4, 8, 4);
    layout()->addWidget(label);
}

void FilterOptionsPanel::addSeparator()
{
    layout()->addWidget(new SeparatorLine(this));

    auto *separator = new QAction(this);
    separator->setSeparator(true);
    m_menuActions.append(separator);
}

void FilterOptionsPanel::addOption(QAction *action)
{
    layout()->addWidget(new OptionRow(action, this));
    m_menuActions.append(action);
}

void FilterOptionsPanel::popupMenu(const QPoint &position)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addActions(m_menuActions);
    menu->setActiveAction(m_menuActions.value(0));
    menu->popup(position);
}

void FilterOptionsPanel::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Design::color(Token::BorderControl));
    painter.setBrush(Design::color(Token::BgRaised));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Design::Size::RADIUS_PANEL, Design::Size::RADIUS_PANEL);
}

PageHeader::PageHeader(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(Design::Size::PAGE_HEADER);

    // Normal bar
    m_normalBar = new QWidget(this);
    m_sidebarButton = createButton(u"panel-left"_s, tr("Show sidebar"), m_normalBar);
    setLabelVisible(m_sidebarButton, false);
    m_backButton = createButton(u"chevron-left"_s, tr("Back"), m_normalBar);
    setLabelVisible(m_backButton, false);
    m_backButton->hide();
    m_titleLabel = new TitleLabel(m_normalBar);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setFont(Design::font(TextStyle::Section));
    m_countLabel = new QLabel(m_normalBar);
    m_countLabel->setFont(Design::font(TextStyle::Body));
    m_countLabel->setForegroundRole(QPalette::PlaceholderText);

    m_filterEdit = new LineEdit(m_normalBar);
    m_filterEdit->setProperty("search", true);
    m_filterEdit->setMinimumWidth(FILTER_WIDTH_MIN);
    m_filterEdit->setMaximumWidth(FILTER_WIDTH);
    m_filterEdit->setFixedHeight(Design::Size::CONTROL);
    m_filterEdit->installEventFilter(this);

    m_searchButton = createButton(u"search"_s, tr("Filter torrents..."), m_normalBar);
    setLabelVisible(m_searchButton, false);
    m_displayButton = createButton(u"sliders"_s, tr("Display"), m_normalBar);
    m_detailsButton = createButton(u"panel-right"_s, tr("Show details"), m_normalBar);
    m_detailsButton->setCheckable(true);
    setLabelVisible(m_detailsButton, false);
    m_addButton = createButton(u"plus"_s, tr("Add torrent"), m_normalBar, u"primary"_s);

    m_normalLayout = new QHBoxLayout(m_normalBar);
    m_normalLayout->setContentsMargins(16, 0, 12, 0);
    m_normalLayout->setSpacing(8);
    m_normalLayout->addWidget(m_sidebarButton);
    m_normalLayout->addWidget(m_backButton);
    m_normalLayout->addWidget(m_titleLabel);
    m_normalLayout->addWidget(m_countLabel);
    m_normalLayout->addStretch(1);
    m_normalLayout->addWidget(m_filterEdit, 100);
    m_normalLayout->addWidget(m_searchButton);
    m_normalLayout->addWidget(m_displayButton);
    m_normalLayout->addWidget(m_detailsButton);
    m_normalLayout->addWidget(m_addButton);

    // Selection bar
    m_selectionBar = new QWidget(this);
    auto *clearButton = createButton(u"close"_s, tr("Clear selection"), m_selectionBar);
    setLabelVisible(clearButton, false);
    m_selectionLabel = new QLabel(m_selectionBar);
    m_selectionLabel->setFont(Design::font(TextStyle::Section));
    m_selectionLayout = new QHBoxLayout(m_selectionBar);
    m_selectionLayout->setContentsMargins(12, 0, 12, 0);
    m_selectionLayout->setSpacing(4);
    m_selectionLayout->addWidget(clearButton);
    m_selectionLayout->addSpacing(4);
    m_selectionLayout->addWidget(m_selectionLabel);
    m_selectionLayout->addStretch(1);

    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(0, 0, 0, 1);
    m_stack->addWidget(m_normalBar);
    m_stack->addWidget(m_selectionBar);

    connect(m_sidebarButton, &QPushButton::clicked, this, &PageHeader::sidebarRequested);
    connect(m_backButton, &QPushButton::clicked, this, &PageHeader::backRequested);
    connect(clearButton, &QPushButton::clicked, this, &PageHeader::selectionCleared);
    connect(m_searchButton, &QPushButton::clicked, this, &PageHeader::showFilterField);

    updateItems();
}

LineEdit *PageHeader::filterEdit() const
{
    return m_filterEdit;
}

QPushButton *PageHeader::displayButton() const
{
    return m_displayButton;
}

QPushButton *PageHeader::detailsButton() const
{
    return m_detailsButton;
}

QPushButton *PageHeader::addButton() const
{
    return m_addButton;
}

void PageHeader::setTitle(const QString &title)
{
    m_titleLabel->setText(title);
    m_titleLabel->setToolTip(title);
    updateItems();
}

void PageHeader::setCount(const QString &count)
{
    m_countLabel->setText(count);
    updateItems();
}

void PageHeader::setPageActions(QWidget *actions)
{
    if (actions == m_pageActions)
        return;

    if (m_pageActions)
        m_pageActions->hide();

    m_pageActions = actions;
    if (actions)
    {
        if (m_normalLayout->indexOf(actions) < 0)
            m_normalLayout->addWidget(actions, 1000);
        actions->show();
    }
}

void PageHeader::setTransferActionsVisible(const bool visible, const bool isListEmpty)
{
    m_areTransferActionsVisible = visible;
    m_isListEmpty = isListEmpty;
    updateItems();
}

void PageHeader::setSidebarButtonVisible(const bool visible)
{
    m_isSidebarButtonVisible = visible;
    updateItems();
}

void PageHeader::setBackButtonVisible(const bool visible)
{
    m_backButton->setVisible(visible);
}

void PageHeader::setNarrow(const bool narrow)
{
    if (narrow == m_isNarrow)
        return;

    m_isNarrow = narrow;
    m_isFilterFieldOpen = !m_filterEdit->text().isEmpty();
    setLabelVisible(m_displayButton, !narrow);
    for (QPushButton *button : asConst(m_selectionButtons))
        setLabelVisible(button, !narrow);
    updateItems();
}

void PageHeader::setSelectionCount(const int count)
{
    const bool showSelection = m_areTransferActionsVisible && (count > 1);
    if (count > 0)
        m_selectionLabel->setText(tr("%1 selected", "%1 is the number of torrents").arg(count));
    if (showSelection)
        m_filterEdit->clearFocus();
    m_stack->setCurrentWidget(showSelection ? m_selectionBar : m_normalBar);
}

QPushButton *PageHeader::addSelectionButton(const QString &iconName, const QString &text)
{
    auto *button = createButton(iconName, text, m_selectionBar);
    m_selectionLayout->addWidget(button);
    m_selectionButtons.append(button);
    if (m_isNarrow)
        setLabelVisible(button, false);
    return button;
}

void PageHeader::showFilterField()
{
    m_isFilterFieldOpen = true;
    m_stack->setCurrentWidget(m_normalBar);
    updateItems();
    m_filterEdit->setFocus();
    m_filterEdit->selectAll();
}

void PageHeader::setFilterOptions(FilterOptionsPanel *panel)
{
    m_filterOptions = panel;
}

bool PageHeader::eventFilter(QObject *object, QEvent *event)
{
    if (object != m_filterEdit)
        return QWidget::eventFilter(object, event);

    switch (event->type())
    {
    case QEvent::FocusIn:
        positionFilterOptions();
        break;

    case QEvent::FocusOut:
        if (m_filterOptions)
            m_filterOptions->hide();
        if (m_isNarrow && m_filterEdit->text().isEmpty())
        {
            m_isFilterFieldOpen = false;
            updateItems();
        }
        break;

    case QEvent::KeyPress:
        if (m_filterOptions && (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Down))
        {
            m_filterOptions->hide();
            m_filterOptions->popupMenu(m_filterEdit->mapToGlobal(QPoint(0, (m_filterEdit->height() + 4))));
            return true;
        }
        break;

    case QEvent::Move:
    case QEvent::Resize:
        if (m_filterOptions && m_filterOptions->isVisible())
            positionFilterOptions();
        break;

    default:
        break;
    }

    return QWidget::eventFilter(object, event);
}

void PageHeader::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.fillRect(QRect(0, (height() - 1), width(), 1), Design::color(Token::BorderDefault));
}

void PageHeader::updateItems()
{
    const bool showActions = m_areTransferActionsVisible && !m_isListEmpty;
    const bool showField = showActions && (!m_isNarrow || m_isFilterFieldOpen);
    const bool hideTitle = m_isNarrow && showField;

    m_sidebarButton->setVisible(m_isSidebarButtonVisible);
    m_titleLabel->setVisible(!hideTitle && !m_titleLabel->text().isEmpty());
    m_countLabel->setVisible(!hideTitle && !m_countLabel->text().isEmpty());
    m_filterEdit->setVisible(showField);
    m_searchButton->setVisible(showActions && !showField);
    m_displayButton->setVisible(showActions);
    m_detailsButton->setVisible(showActions && !m_isNarrow);
    m_addButton->setVisible(m_areTransferActionsVisible);
}

void PageHeader::positionFilterOptions()
{
    if (!m_filterOptions)
        return;

    m_filterOptions->adjustSize();
    m_filterOptions->resize(qMax(m_filterEdit->width(), m_filterOptions->sizeHint().width()), m_filterOptions->sizeHint().height());
    m_filterOptions->move(m_filterEdit->mapTo(m_filterOptions->parentWidget(), QPoint(0, (m_filterEdit->height() + 4))));
    m_filterOptions->show();
    m_filterOptions->raise();
}
