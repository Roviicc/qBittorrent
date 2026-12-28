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


#include "feedback.h"

#include <algorithm>

#include <QAccessible>
#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QScrollArea>
#include <QShortcut>
#include <QScrollBar>
#include <QStyle>
#include <QTimer>

#include "base/global.h"
#include "designicons.h"
#include "designtokens.h"
#include "dialogframe.h"

using namespace std::chrono_literals;

using Design::TextStyle;
using Design::Token;

namespace
{
    const int ERROR_ICON_SIZE = 14;
    const int TOAST_MARGIN = 24;
    const int TOAST_MARGIN_DIALOG = 12;
    const int TOAST_SHADOW = 16;
    const int SLIDE_DISTANCE = 4;
    const std::chrono::milliseconds TOAST_TIMEOUT = 10s;

    void announce(QWidget *widget, const QString &text)
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        QAccessibleAnnouncementEvent event {widget, text};
        QAccessible::updateAccessibility(&event);
#else
        Q_UNUSED(widget)
        Q_UNUSED(text)
#endif
    }
}

// FieldError

FieldError::FieldError(QWidget *parent)
    : QWidget(parent)
    , m_label {new QLabel(this)}
{
    m_label->setFont(Design::font(TextStyle::Caption));
    m_label->setTextFormat(Qt::PlainText);
    m_label->setWordWrap(true);
    QPalette palette = m_label->palette();
    palette.setColor(QPalette::WindowText, Design::color(Token::StatusError));
    m_label->setPalette(palette);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins((ERROR_ICON_SIZE + 4), 0, 0, 0);
    layout->addWidget(m_label);
    hide();
}

void FieldError::setField(QWidget *field)
{
    m_field = field->focusProxy() ? field->focusProxy() : field;
}

void FieldError::setText(const QString &text)
{
    if (m_label->text() == text)
        return;

    m_label->setText(text);
    setVisible(!text.isEmpty());
    if (m_field)
    {
        m_field->setProperty("invalid", !text.isEmpty());
        m_field->setAccessibleDescription(text);
        m_field->update();
    }
    if (!text.isEmpty())
        announce(this, text);
}

bool FieldError::isActive() const
{
    return !m_label->text().isEmpty();
}

void FieldError::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    const QRect iconRect {(isRightToLeft() ? (width() - ERROR_ICON_SIZE) : 0), 1, ERROR_ICON_SIZE, ERROR_ICON_SIZE};
    Design::paintIcon(&painter, iconRect, u"error-circle"_s, Design::color(Token::StatusError));
}

// Banner

Banner::Banner(const Type type, QWidget *parent)
    : QWidget(parent)
    , m_type {type}
    , m_label {new QLabel(this)}
    , m_layout {new QBoxLayout(QBoxLayout::LeftToRight, this)}
    , m_buttonsLayout {new QHBoxLayout}
{
    m_label->setWordWrap(true);
    m_label->setTextFormat(Qt::PlainText);
    m_layout->setContentsMargins((12 + Design::Size::ICON + 12), 8, 8, 8);
    m_layout->setSpacing(8);
    m_layout->addWidget(m_label, 1);
    m_buttonsLayout->setSpacing(8);
    m_layout->addLayout(m_buttonsLayout);
    setMinimumHeight(44);
}

void Banner::setText(const QString &text)
{
    m_label->setText(text);
}

QPushButton *Banner::addButton(const QString &text)
{
    auto *button = new QPushButton(text, this);
    m_buttonsLayout->addWidget(button);
    return button;
}

void Banner::setNarrow(const bool value)
{
    m_layout->setDirection(value ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    m_layout->setAlignment(m_buttonsLayout, (value ? Qt::AlignLeading : Qt::Alignment()));
    update();
}

void Banner::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Design::color(Token::BorderDefault));
    painter.setBrush(Design::color(Token::BgRaised));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

    const QRect iconRect = QStyle::visualRect(layoutDirection(), rect()
            , {12, (m_label->geometry().center().y() - (Design::Size::ICON / 2)), Design::Size::ICON, Design::Size::ICON});
    switch (m_type)
    {
    case Type::Info:
        Design::paintIcon(&painter, iconRect, u"info-circle"_s, Design::color(Token::TextSecondary));
        break;
    case Type::Warning:
        Design::paintIcon(&painter, iconRect, u"warning"_s, Design::color(Token::StatusWarning));
        break;
    case Type::Error:
        Design::paintIcon(&painter, iconRect, u"error-circle"_s, Design::color(Token::StatusError));
        break;
    }
}

// DisclosureButton

DisclosureButton::DisclosureButton(QWidget *parent)
    : QPushButton(parent)
{
    setProperty("kind", u"disclosure"_s);
    setCheckable(true);
    setAutoDefault(false);
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(this, &QAbstractButton::toggled, this, [this](const bool checked)
    {
        if (m_content)
            m_content->setVisible(checked);
    });
    connect(this, &QAbstractButton::clicked, this, [this]
    {
        // The layout gets its new size later
        QTimer::singleShot(0, this, &DisclosureButton::revealContent);
    });
}

void DisclosureButton::setContent(QWidget *content)
{
    m_content = content;
    content->setVisible(isChecked());
}

void DisclosureButton::revealContent()
{
    // The page scrolls just enough to show the beginning of the content below the button
    for (QWidget *parent = parentWidget(); parent; parent = parent->parentWidget())
    {
        if (auto *scrollArea = qobject_cast<QScrollArea *>(parent); scrollArea && scrollArea->widget() && isChecked())
        {
            const int top = mapTo(scrollArea->widget(), QPoint()).y();
            const int bottom = top + height() + (m_content ? m_content->height() : 0);
            QScrollBar *scrollBar = scrollArea->verticalScrollBar();
            scrollBar->setValue(std::max(scrollBar->value(), std::min(top, (bottom - scrollArea->viewport()->height()))));
            return;
        }
    }
}

void DisclosureButton::setExpanded(const bool value)
{
    setChecked(value);
}

// Toast

Toast *Toast::show(QWidget *window, const Type type, const QString &text, const QString &actionText)
{
    for (QObject *child : asConst(window->children()))
    {
        if (auto *toast = qobject_cast<Toast *>(child); toast && !toast->m_isLeaving)
            toast->leave();
    }

    return new Toast(window, type, text, actionText);
}

void Toast::showRemoved(const QWidget *widget, const QString &text, const std::function<void ()> &undo)
{
    Toast *toast = show(widget->window(), Type::Plain, text, tr("Undo"));
    connect(toast, &Toast::actionTriggered, toast, undo);
}

QString Toast::removedText(const QString &name)
{
    return tr("Removed “%1”.", "Removed “ubuntu-linux-iso”.").arg(name);
}

Toast::Toast(QWidget *window, const Type type, const QString &text, const QString &actionText)
    : QWidget(window)
    , m_type {type}
{
    auto *label = new QLabel(text, this);
    label->setFont(Design::font(TextStyle::BodyMedium));
    label->setTextFormat(Qt::PlainText);

    auto *layout = new QHBoxLayout(this);
    const int iconSpace = (type == Type::Plain) ? 0 : (Design::Size::ICON + 12);
    layout->setContentsMargins((TOAST_SHADOW + 16 + iconSpace), (TOAST_SHADOW + 8), (TOAST_SHADOW + (actionText.isEmpty() ? 16 : 8)), (TOAST_SHADOW + 8));
    layout->setSpacing(12);
    layout->addWidget(label);
    if (!actionText.isEmpty())
    {
        auto *button = new QPushButton(actionText, this);
        button->setProperty("kind", u"ghost"_s);
        layout->addWidget(button);
        connect(button, &QAbstractButton::clicked, this, &Toast::useAction);

        // Without a mouse: Tab goes from the current place to the button and back
        m_button = button;
        button->installEventFilter(this);
        m_lastFocusWidget = window->focusWidget();
        if (m_lastFocusWidget)
            QWidget::setTabOrder(m_lastFocusWidget, button);
        // The action of a plain message is always "Undo"
        if (type == Type::Plain)
            connect(new QShortcut(QKeySequence::Undo, this), &QShortcut::activated, this, &Toast::useAction);
    }
    else
    {
        label->setMinimumHeight(24);
    }

    // A long name is cut, so that the message fits into the window
    const int maxWidth = window->width() - (2 * TOAST_MARGIN);
    if (const int extra = (sizeHint().width() - maxWidth); extra > 0)
        label->setText(label->fontMetrics().elidedText(text, Qt::ElideMiddle, qMax(120, (label->sizeHint().width() - extra))));

    adjustSize();
    window->installEventFilter(this);

    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &Toast::leave);
    m_timer.start(TOAST_TIMEOUT);

    move(restPosition());
    raise();
    QWidget::show();
    announce(this, text);

    if (!Design::isMotionReduced())
    {
        auto *effect = new QGraphicsOpacityEffect(this);
        effect->setOpacity(0);
        setGraphicsEffect(effect);
        auto *fade = new QPropertyAnimation(effect, "opacity", this);
        fade->setEndValue(1.0);
        auto *slide = new QPropertyAnimation(this, "pos", this);
        slide->setStartValue(restPosition() + QPoint(0, SLIDE_DISTANCE));
        slide->setEndValue(restPosition());
        auto *group = new QParallelAnimationGroup(this);
        for (QPropertyAnimation *animation : {fade, slide})
        {
            animation->setDuration(Design::duration(Design::Motion::Base));
            animation->setEasingCurve(Design::enterCurve());
            group->addAnimation(animation);
        }
        group->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

QPoint Toast::restPosition() const
{
    const QWidget *window = parentWidget();
    if (!window)
        return pos();

    // The buttons of a dialog stay free
    if (const auto *frame = window->findChild<DialogFrame *>(Qt::FindDirectChildrenOnly))
    {
        const QRect body = frame->bodyRect();
        const int left = isRightToLeft() ? (body.left() + TOAST_MARGIN_DIALOG - TOAST_SHADOW)
                : (body.left() + body.width() - width() - TOAST_MARGIN_DIALOG + TOAST_SHADOW);
        return {left, (body.top() + body.height() - height() - TOAST_MARGIN_DIALOG + TOAST_SHADOW)};
    }

    const int x = isRightToLeft() ? (TOAST_MARGIN - TOAST_SHADOW) : (window->width() - width() - TOAST_MARGIN + TOAST_SHADOW);
    return {x, (window->height() - height() - TOAST_MARGIN - Design::Size::STATUS_BAR + TOAST_SHADOW)};
}

void Toast::useAction()
{
    if (m_isLeaving)
        return;

    m_isActionUsed = true;
    emit actionTriggered();
    leave();
}

void Toast::leave()
{
    if (m_isLeaving)
        return;

    m_isLeaving = true;
    m_timer.stop();
    if (m_button)
    {
        if (m_button->hasFocus() && m_lastFocusWidget)
            m_lastFocusWidget->setFocus(Qt::OtherFocusReason);
        m_button->setFocusPolicy(Qt::NoFocus);
    }
    if (!m_isActionUsed)
        emit expired();

    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(graphicsEffect());
    if (!effect)
    {
        hide();
        deleteLater();
        return;
    }

    auto *fade = new QPropertyAnimation(effect, "opacity", this);
    fade->setDuration(Design::duration(Design::Motion::Quick));
    fade->setEasingCurve(Design::exitCurve());
    fade->setEndValue(0.0);
    connect(fade, &QAbstractAnimation::finished, this, &QObject::deleteLater);
    fade->start();
}

bool Toast::eventFilter(QObject *object, QEvent *event)
{
    if ((object == parentWidget()) && (event->type() == QEvent::Resize))
        move(restPosition());
    else if ((object == m_button) && (event->type() == QEvent::FocusIn))
        m_timer.stop();
    else if ((object == m_button) && (event->type() == QEvent::FocusOut) && !m_isLeaving)
        m_timer.start(TOAST_TIMEOUT);
    return QWidget::eventFilter(object, event);
}

void Toast::enterEvent(QEnterEvent *event)
{
    // The message waits while the pointer is on it
    if (!m_isLeaving)
        m_timer.stop();
    QWidget::enterEvent(event);
}

void Toast::leaveEvent(QEvent *event)
{
    if (!m_isLeaving)
        m_timer.start(TOAST_TIMEOUT);
    QWidget::leaveEvent(event);
}

void Toast::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF surface = QRectF(rect()).adjusted(TOAST_SHADOW, TOAST_SHADOW, -TOAST_SHADOW, -TOAST_SHADOW);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 3));
    for (int i = TOAST_SHADOW; i > 0; i -= 2)
        painter.drawRoundedRect(surface.adjusted(-i, (4 - i), i, i).intersected(rect()), (Design::Size::RADIUS_PANEL + i), (Design::Size::RADIUS_PANEL + i));

    painter.setPen(Design::color(Token::BorderDefault));
    painter.setBrush(Design::color(Token::BgRaised));
    painter.drawRoundedRect(surface.adjusted(0.5, 0.5, -0.5, -0.5), Design::Size::RADIUS_PANEL, Design::Size::RADIUS_PANEL);

    const QRect iconRect = QStyle::visualRect(layoutDirection(), rect()
            , {(TOAST_SHADOW + 16), ((height() - Design::Size::ICON) / 2), Design::Size::ICON, Design::Size::ICON});
    switch (m_type)
    {
    case Type::Plain:
        break;
    case Type::Info:
        Design::paintIcon(&painter, iconRect, u"info-circle"_s, Design::color(Token::TextSecondary));
        break;
    case Type::Success:
        Design::paintIcon(&painter, iconRect, u"check-circle"_s, Design::color(Token::StatusCompleted));
        break;
    case Type::Error:
        Design::paintIcon(&painter, iconRect, u"error-circle"_s, Design::color(Token::StatusError));
        break;
    }
}
