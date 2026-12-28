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

#include "designstyle.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFocusFrame>
#include <QFont>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QStyleOption>
#include <QTabBar>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeView>

#include "base/global.h"
#include "designicons.h"
#include "dialogframe.h"
#include "designtokens.h"
#include "navigationsidebar.h"
#include "windowsupport.h"

using Design::Token;

namespace
{
    const int BUTTON_PADDING = 12;
    const int BUTTON_PADDING_SMALL = 8;
    const int BUTTON_SPACING = 6;
    const int FIELD_PADDING = 10;
    const int CHECK_SIZE = 16;
    // The focus ring around a check box or a switch
    const int FOCUS_RING_ROOM = 3;
    const int SWITCH_WIDTH = 32;
    const int SWITCH_HEIGHT = 18;
    const int MENU_PADDING = 4;
    const int MENU_ICON_SPACE = 28;

    class PainterGuard
    {
    public:
        explicit PainterGuard(QPainter *painter)
            : m_painter {painter}
        {
            m_painter->save();
            m_painter->setRenderHint(QPainter::Antialiasing);
        }

        ~PainterGuard()
        {
            m_painter->restore();
        }

    private:
        QPainter *m_painter = nullptr;
    };

    void drawBox(QPainter *painter, const QRectF &rect, const qreal radius, const QColor &fill, const QColor &border = {}, const qreal borderWidth = 1)
    {
        painter->setBrush(fill.isValid() ? QBrush(fill) : Qt::NoBrush);
        if (border.isValid())
        {
            painter->setPen(QPen(border, borderWidth));
            const qreal inset = borderWidth / 2;
            painter->drawRoundedRect(rect.adjusted(inset, inset, -inset, -inset), (radius - inset), (radius - inset));
        }
        else
        {
            painter->setPen(Qt::NoPen);
            painter->drawRoundedRect(rect, radius, radius);
        }
    }

    QString buttonKind(const QWidget *widget, const QStyleOption *option)
    {
        if (!widget)
            return {};

        if (const QVariant kind = widget->property("kind"); kind.isValid())
            return kind.toString();

        // One main button per dialog: the one that confirms
        const auto *button = qobject_cast<const QPushButton *>(widget);
        if (const auto *box = button ? qobject_cast<const QDialogButtonBox *>(button->parentWidget()) : nullptr)
        {
            const auto role = box->buttonRole(const_cast<QPushButton *>(button));
            if ((role == QDialogButtonBox::AcceptRole) || (role == QDialogButtonBox::YesRole))
                return u"primary"_s;
            if (role == QDialogButtonBox::DestructiveRole)
                return u"danger"_s;
        }

        const auto *buttonOption = qstyleoption_cast<const QStyleOptionButton *>(option);
        if (buttonOption && (buttonOption->features & QStyleOptionButton::Flat))
            return u"ghost"_s;
        return {};
    }

    // Buttons without a border
    bool isPlainKind(const QString &kind)
    {
        return (kind == u"ghost") || (kind == u"tab") || (kind == u"quiet") || (kind == u"disclosure") || (kind == u"toggle");
    }

    bool hasSmallPadding(const QString &kind)
    {
        return (kind == u"tab") || (kind == u"quiet");
    }

    int buttonPadding(const QString &kind)
    {
        // The text of a disclosure button is aligned with the fields around it
        if (kind == u"disclosure")
            return 0;
        return hasSmallPadding(kind) ? BUTTON_PADDING_SMALL : BUTTON_PADDING;
    }

    bool hasChevron(const QString &kind, const QStyleOptionButton *button)
    {
        return (kind == u"disclosure") || button->features.testFlag(QStyleOptionButton::HasMenu);
    }

    bool isFilledKind(const QString &kind)
    {
        return (kind == u"primary") || (kind == u"danger");
    }

    bool hasFieldFrame(const QWidget *widget)
    {
        // The line edit inside a combo box or a spin box is drawn by its parent
        const QWidget *parent = widget ? widget->parentWidget() : nullptr;
        return !qobject_cast<const QComboBox *>(parent) && !qobject_cast<const QAbstractSpinBox *>(parent);
    }

    bool showsKeyboardFocus(const QStyleOption *option)
    {
        return option->state.testFlags(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange);
    }

    void drawField(QPainter *painter, const QStyleOption *option, const QWidget *widget)
    {
        const bool enabled = option->state.testFlag(QStyle::State_Enabled);
        const bool focused = option->state.testFlag(QStyle::State_HasFocus);
        const bool invalid = widget && widget->property("invalid").toBool();
        const bool pill = widget && widget->property("search").toBool();
        const qreal radius = pill ? (option->rect.height() / 2.0) : Design::Size::RADIUS_CONTROL;

        const QColor border = invalid ? Design::color(Token::StatusError)
                : focused ? Design::color(Token::BorderFocus)
                : enabled ? Design::color(Token::BorderField) : Design::color(Token::BorderControl);
        drawBox(painter, option->rect, radius, Design::color(enabled ? Token::BgRaised : Token::BgHover), border, (focused || invalid) ? 2 : 1);
    }

    void drawChevron(QPainter *painter, const QRect &rect, const QString &name, const bool enabled = true)
    {
        QColor color = Design::color(Token::TextSecondary);
        if (!enabled)
            color.setAlphaF(0.45f);
        const QRect iconRect = QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, {Design::Size::ICON, Design::Size::ICON}, rect);
        Design::paintIcon(painter, iconRect, name, color);
    }

    // Text of several lines that the user can write
    bool isTextBox(const QWidget *widget)
    {
        const auto *area = qobject_cast<const QAbstractScrollArea *>(widget);
        if (!area || (area->frameShape() == QFrame::NoFrame))
            return false;

        if (const auto *textEdit = qobject_cast<const QTextEdit *>(widget))
            return !textEdit->isReadOnly();
        if (const auto *textEdit = qobject_cast<const QPlainTextEdit *>(widget))
            return !textEdit->isReadOnly();
        return false;
    }

    // A label above its field needs no colon
    void removeColon(QLabel *label)
    {
        QString text = label->text();
        if (text.endsWith(u':') || text.endsWith(u'\uff1a'))
        {
            text.chop(1);
            label->setText(text.trimmed());
        }
    }

    // Forms choose the role of a label with the property "textStyle"
    void polishLabel(QLabel *label)
    {
        const QString style = label->property("textStyle").toString();
        if (style.isEmpty())
            return;

        if (style == u"field")
        {
            label->setFont(Design::font(Design::TextStyle::BodyMedium));
        }
        else if (style == u"section")
        {
            label->setFont(Design::font(Design::TextStyle::Section));
        }
        else if (style == u"caption")
        {
            label->setFont(Design::font(Design::TextStyle::Caption));
            label->setForegroundRole(QPalette::PlaceholderText);
        }
        else if (style == u"secondary")
        {
            label->setForegroundRole(QPalette::PlaceholderText);
        }
    }

    const QTabBar *tabBar(const QWidget *widget)
    {
        return qobject_cast<const QTabBar *>(widget);
    }
}

DesignStyle::DesignStyle()
    : QProxyStyle(u"Fusion"_s)
{
    setObjectName(u"qbittorrent"_s);
}

QPalette DesignStyle::standardPalette() const
{
    return Design::palette();
}

void DesignStyle::polish(QApplication *app)
{
    QProxyStyle::polish(app);
    app->installEventFilter(this);
}

void DesignStyle::unpolish(QApplication *app)
{
    app->removeEventFilter(this);
    QProxyStyle::unpolish(app);
}

bool DesignStyle::eventFilter(QObject *object, QEvent *event)
{
    // The focus ring is shown only while the user works with the keyboard.
    // Qt itself notices only the Tab key.
    const auto updateFocusFrame = [this](QWidget *widget)
    {
        // The headings of the sidebar draw their own ring
        const bool hasFrame = m_isKeyboardUsed && !qobject_cast<SidebarSectionButton *>(widget)
                && (qobject_cast<QCheckBox *>(widget) || qobject_cast<QRadioButton *>(widget));
        // The frame belongs to the window of the last widget and can be deleted with it
        if (hasFrame && !m_focusFrame)
            m_focusFrame = new QFocusFrame;
        if (m_focusFrame)
            m_focusFrame->setWidget(hasFrame ? widget : nullptr);
    };
    const auto setKeyboardUsed = [this, updateFocusFrame](QWidget *widget, const bool isUsed)
    {
        m_isKeyboardUsed = isUsed;
        QWidget *window = widget->window();
        if (window->testAttribute(Qt::WA_KeyboardFocusChange) == isUsed)
            return;

        window->setAttribute(Qt::WA_KeyboardFocusChange, isUsed);
        updateFocusFrame(window->focusWidget());
        if (QWidget *focusWidget = window->focusWidget())
            focusWidget->update();
        if (const auto *view = qobject_cast<QAbstractItemView *>(window->focusWidget()))
            view->viewport()->update();
    };

    if (event->type() == QEvent::WindowTitleChange)
    {
        if (auto *messageBox = qobject_cast<QMessageBox *>(object))
            DialogFrame::prepareMessageBox(messageBox);
    }
    else if (event->type() == QEvent::Polish)
    {
        if (auto *messageBox = qobject_cast<QMessageBox *>(object))
            DialogFrame::attachToMessageBox(messageBox);
    }
    else if ((event->type() == QEvent::FocusIn) || (event->type() == QEvent::FocusOut))
    {
        if (qobject_cast<QCheckBox *>(object) || qobject_cast<QRadioButton *>(object))
            updateFocusFrame((event->type() == QEvent::FocusIn) ? static_cast<QWidget *>(object) : nullptr);

        // A text with links gets the focus first, and its first link only with one more key press
        if (auto *label = qobject_cast<QLabel *>(object); label && (event->type() == QEvent::FocusIn)
                && label->textInteractionFlags().testFlag(Qt::LinksAccessibleByKeyboard))
        {
            const Qt::FocusReason reason = static_cast<QFocusEvent *>(event)->reason();
            if ((reason == Qt::TabFocusReason) || (reason == Qt::BacktabFocusReason))
            {
                QMetaObject::invokeMethod(label, [label, reason]
                {
                    if (!label->hasFocus())
                        return;
                    const bool isForward = (reason == Qt::TabFocusReason);
                    QKeyEvent keyEvent {QEvent::KeyPress, (isForward ? Qt::Key_Tab : Qt::Key_Backtab)
                        , (isForward ? Qt::NoModifier : Qt::ShiftModifier)};
                    QCoreApplication::sendEvent(label, &keyEvent);
                }, Qt::QueuedConnection);
            }
        }
    }
    else if (event->type() == QEvent::Wheel)
    {
        // Scrolling a page must not change the numbers that pass under the pointer
        const auto *spinBox = qobject_cast<QAbstractSpinBox *>(object);
        if ((spinBox && !spinBox->hasFocus()) || qobject_cast<QComboBox *>(object))
        {
            event->ignore();
            return true;
        }
    }
    else if (event->type() == QEvent::Show)
    {
        // The text is not known yet when the label is polished
        if (auto *label = qobject_cast<QLabel *>(object); label && (label->property("textStyle").toString() == u"field"))
            removeColon(label);
    }
    else if (event->type() == QEvent::MouseButtonPress)
    {
        if (auto *widget = qobject_cast<QWidget *>(object))
            setKeyboardUsed(widget, false);
    }
    else if (event->type() == QEvent::KeyPress)
    {
        switch (static_cast<QKeyEvent *>(event)->key())
        {
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_Left:
        case Qt::Key_Right:
        case Qt::Key_Home:
        case Qt::Key_End:
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
        case Qt::Key_Delete:
            if (auto *widget = qobject_cast<QWidget *>(object))
                setKeyboardUsed(widget, true);
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            // Qt itself clicks the focused button only in dialogs, and there not every kind of button
            if (static_cast<QKeyEvent *>(event)->modifiers() & ~Qt::KeypadModifier)
                break;
            if (qobject_cast<QPushButton *>(object) || qobject_cast<QToolButton *>(object)
                || qobject_cast<SidebarButton *>(object) || qobject_cast<SidebarSectionButton *>(object))
            {
                if (!static_cast<QKeyEvent *>(event)->isAutoRepeat())
                    static_cast<QAbstractButton *>(object)->click();
                return true;
            }
            break;
        default:
            break;
        }
    }

    return QProxyStyle::eventFilter(object, event);
}

void DesignStyle::polish(QPalette &palette)
{
    palette = Design::palette();
}

void DesignStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);

    if (qobject_cast<QAbstractButton *>(widget) || qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)
            || qobject_cast<QLineEdit *>(widget) || qobject_cast<QTabBar *>(widget) || qobject_cast<QHeaderView *>(widget)
            || qobject_cast<QScrollBar *>(widget))
    {
        widget->setAttribute(Qt::WA_Hover);
    }

    // Scrolling a page must not move the focus either
    if ((qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSpinBox *>(widget)) && (widget->focusPolicy() == Qt::WheelFocus))
        widget->setFocusPolicy(Qt::StrongFocus);

    if (const auto *view = qobject_cast<QAbstractItemView *>(widget))
        view->viewport()->setAttribute(Qt::WA_Hover);

    // The system can have its own fonts for menus, lists and other widgets. Qt loads them again when
    // the color scheme changes. Setting the font of the application removes them.
    if (const QFont bodyFont = Design::font(Design::TextStyle::Body); QApplication::font(widget).family() != bodyFont.family())
        QApplication::setFont(bodyFont);

    // Rounded corners need a window that can be transparent
    if (widget->inherits("QMenu") || widget->inherits("QComboBoxPrivateContainer") || widget->inherits("QTipLabel"))
    {
        if (!widget->testAttribute(Qt::WA_WState_Created) && Design::hasTransparentWindows())
        {
#ifdef Q_OS_WIN
            // Windows makes only frameless windows transparent, and its own shadow has square corners
            widget->setWindowFlags(widget->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
#endif
            widget->setAttribute(Qt::WA_TranslucentBackground);
        }
    }

    if (auto *label = qobject_cast<QLabel *>(widget))
        polishLabel(label);

    if (isTextBox(widget))
    {
        // The frame draws the background, so that the corners stay round
        static_cast<QAbstractScrollArea *>(widget)->viewport()->setAutoFillBackground(false);
        const int padding = 8;
        if (auto *textEdit = qobject_cast<QTextEdit *>(widget))
            textEdit->document()->setDocumentMargin(padding);
        else if (auto *plainTextEdit = qobject_cast<QPlainTextEdit *>(widget))
            plainTextEdit->document()->setDocumentMargin(padding);
    }

    if (qobject_cast<QDialog *>(widget))
    {
        QPalette palette = widget->palette();
        palette.setColor(QPalette::Window, Design::color(Token::BgSurface));
        widget->setPalette(palette);
    }
}

void DesignStyle::unpolish(QWidget *widget)
{
    if (qobject_cast<QDialog *>(widget))
        widget->setPalette({});

    QProxyStyle::unpolish(widget);
}

void DesignStyle::drawFocusRing(QPainter *painter, const QRectF &rect, const qreal radius)
{
    const PainterGuard guard {painter};
    drawBox(painter, rect, radius, {}, Design::color(Token::BorderFocus), 2);
}

void DesignStyle::drawCheckIndicator(QPainter *painter, const QRectF &rect, const Qt::CheckState state, const bool enabled, const bool hovered)
{
    const PainterGuard guard {painter};
    if (!enabled)
        painter->setOpacity(painter->opacity() * 0.45);

    if (state == Qt::Unchecked)
    {
        drawBox(painter, rect, 4, Design::color(hovered ? Token::BgHover : Token::BgRaised), Design::color(Token::BorderField));
        return;
    }

    drawBox(painter, rect, 4, Design::color(hovered ? Token::BgFillHover : Token::BgFill));
    Design::paintIcon(painter, rect.adjusted(1, 1, -1, -1), ((state == Qt::Checked) ? u"check-filled"_s : u"minus-filled"_s), Design::color(Token::TextOnFill));
}

void DesignStyle::drawProgress(QPainter *painter, const QRectF &rect, const qreal ratio, const QColor &fill)
{
    const PainterGuard guard {painter};
    const qreal radius = rect.height() / 2;
    drawBox(painter, rect, radius, Design::color(Token::BgTrack));

    const qreal bounded = qBound<qreal>(0, ratio, 1);
    if (bounded <= 0)
        return;

    QRectF filled = rect;
    filled.setWidth(qMax(rect.height(), (rect.width() * bounded)));
    if (painter->layoutDirection() == Qt::RightToLeft)
        filled.moveRight(rect.right());
    drawBox(painter, filled, radius, fill);
}

void DesignStyle::drawPrimitive(const PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const bool enabled = option->state.testFlag(State_Enabled);
    const bool hovered = enabled && option->state.testFlag(State_MouseOver);
    const bool pressed = enabled && option->state.testFlag(State_Sunken);

    switch (element)
    {
    case PE_PanelButtonCommand:
    {
        const PainterGuard guard {painter};
        const QString kind = buttonKind(widget, option);
        const QRectF rect = option->rect;
        const qreal radius = qMin(rect.height(), rect.width()) / 2;
        if (!enabled)
            painter->setOpacity(0.45);

        if (kind == u"primary")
        {
            drawBox(painter, rect, radius, Design::color(pressed ? Token::BgFillPressed : hovered ? Token::BgFillHover : Token::BgFill));
        }
        else if (kind == u"danger")
        {
            const QColor fill = Design::color(Token::BgFillDanger);
            drawBox(painter, rect, radius, (pressed ? fill.darker(125) : hovered ? fill.darker(112) : fill));
        }
        else if (kind == u"disclosure")
        {
            // Text only
        }
        else if (isPlainKind(kind))
        {
            // A toggle shows its state with a check mark
            if (pressed || (option->state.testFlag(State_On) && (kind != u"toggle")))
                drawBox(painter, rect, radius, Design::color(Token::BgNavSelected));
            else if (hovered)
                drawBox(painter, rect, radius, Design::color(Token::BgHover));
        }
        else
        {
            const Token fill = (pressed || option->state.testFlag(State_On)) ? Token::BgNavSelected : hovered ? Token::BgHover : Token::BgRaised;
            drawBox(painter, rect, radius, Design::color(fill), Design::color(Token::BorderControl));
        }
        return;
    }

    case PE_PanelButtonTool:
    {
        const PainterGuard guard {painter};
        const QRectF rect = option->rect;
        const qreal radius = qMin(rect.height(), rect.width()) / 2;
        if (pressed || option->state.testFlag(State_On))
            drawBox(painter, rect, radius, Design::color(Token::BgNavSelected));
        else if (hovered)
            drawBox(painter, rect, radius, Design::color(Token::BgHover));
        return;
    }

    case PE_FrameFocusRect:
        // Lists do not say who asks for the frame
        if (!m_isKeyboardUsed)
            return;
        drawFocusRing(painter, option->rect, qMin<qreal>(Design::Size::RADIUS_CONTROL, (option->rect.height() / 2.0)));
        return;

    case PE_FrameDefaultButton:
    case PE_PanelScrollAreaCorner:
        return;

    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck:
    {
        const Qt::CheckState state = option->state.testFlag(State_NoChange) ? Qt::PartiallyChecked
                : option->state.testFlag(State_On) ? Qt::Checked : Qt::Unchecked;

        if (widget && widget->property("switch").toBool())
        {
            const PainterGuard guard {painter};
            if (!enabled)
                painter->setOpacity(0.45);
            const QSize size {pixelMetric(PM_IndicatorWidth, option, widget), pixelMetric(PM_IndicatorHeight, option, widget)};
            const QRectF rect = alignedRect(option->direction, Qt::AlignCenter, size, option->rect);
            const bool on = (state == Qt::Checked);
            drawBox(painter, rect, (rect.height() / 2), Design::color(on ? (hovered ? Token::BgFillHover : Token::BgFill) : Token::BorderField));
            const qreal knobSize = rect.height() - 4;
            const bool atEnd = (on == (option->direction == Qt::LeftToRight));
            drawBox(painter, {(atEnd ? (rect.right() - knobSize - 2) : (rect.left() + 2)), (rect.top() + 2), knobSize, knobSize}, (knobSize / 2), Qt::white);
            return;
        }

        const QRect rect = alignedRect(option->direction, Qt::AlignCenter, {CHECK_SIZE, CHECK_SIZE}, option->rect);
        drawCheckIndicator(painter, rect, state, enabled, hovered);
        return;
    }

    case PE_IndicatorRadioButton:
    {
        const PainterGuard guard {painter};
        if (!enabled)
            painter->setOpacity(0.45);
        const QRectF rect = alignedRect(option->direction, Qt::AlignCenter, {CHECK_SIZE, CHECK_SIZE}, option->rect);
        if (option->state.testFlag(State_On))
        {
            drawBox(painter, rect, 8, Design::color(hovered ? Token::BgFillHover : Token::BgFill));
            drawBox(painter, rect.adjusted(5, 5, -5, -5), 3, Design::color(Token::TextOnFill));
        }
        else
        {
            drawBox(painter, rect, 8, Design::color(hovered ? Token::BgHover : Token::BgRaised), Design::color(Token::BorderField));
        }
        return;
    }

    case PE_PanelLineEdit:
        if (const auto *frameOption = qstyleoption_cast<const QStyleOptionFrame *>(option); frameOption && (frameOption->lineWidth <= 0))
            return;
        if (hasFieldFrame(widget))
        {
            const PainterGuard guard {painter};
            drawField(painter, option, widget);
        }
        return;

    case PE_FrameLineEdit:
        return;

    case PE_Frame:
    {
        const auto *frameOption = qstyleoption_cast<const QStyleOptionFrame *>(option);
        if (frameOption && (frameOption->lineWidth <= 0))
            return;
        const PainterGuard guard {painter};
        if (isTextBox(widget))
        {
            drawField(painter, option, widget);
            return;
        }
        const bool focused = option->state.testFlag(State_HasFocus) && (widget && widget->inherits("QAbstractScrollArea"));
        drawBox(painter, option->rect, Design::Size::RADIUS_CONTROL, {}, Design::color(focused ? Token::BorderFocus : Token::BorderDefault));
        return;
    }

    case PE_FrameGroupBox:
    {
        const PainterGuard guard {painter};
        drawBox(painter, option->rect, Design::Size::RADIUS_PANEL, Design::color(Token::BgRaised), Design::color(Token::BorderDefault));
        return;
    }

    case PE_FrameTabWidget:
    case PE_FrameTabBarBase:
        return;

    case PE_PanelItemViewRow:
    {
        const auto *viewOption = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        if (viewOption && viewOption->features.testFlag(QStyleOptionViewItem::Alternate))
            painter->fillRect(option->rect, Design::color(Token::BgHover));
        return;
    }

    case PE_PanelItemViewItem:
    {
        const auto *viewOption = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        if (!viewOption)
            break;

        if (viewOption->backgroundBrush.style() != Qt::NoBrush)
            painter->fillRect(option->rect, viewOption->backgroundBrush);

        const bool selected = option->state.testFlag(State_Selected);
        if (!selected && !hovered)
            return;

        // The first and the last column get the round corners of the row
        const PainterGuard guard {painter};
        const auto position = viewOption->viewItemPosition;
        const bool isFirst = (position == QStyleOptionViewItem::Beginning) || (position == QStyleOptionViewItem::OnlyOne) || (position == QStyleOptionViewItem::Invalid);
        const bool isLast = (position == QStyleOptionViewItem::End) || (position == QStyleOptionViewItem::OnlyOne) || (position == QStyleOptionViewItem::Invalid);
        QRectF rect = option->rect;
        painter->setClipRect(rect);
        if (!isFirst)
            rect.setLeft(rect.left() - 12);
        if (!isLast)
            rect.setRight(rect.right() + 12);
        drawBox(painter, rect, Design::Size::RADIUS_CONTROL, Design::color(selected ? Token::BgSelected : Token::BgHover));
        return;
    }

    case PE_IndicatorBranch:
        if (option->state.testFlag(State_Children))
        {
            const PainterGuard guard {painter};
            const QString closed = (option->direction == Qt::LeftToRight) ? u"chevron-right"_s : u"chevron-left"_s;
            drawChevron(painter, option->rect, (option->state.testFlag(State_Open) ? u"chevron-down"_s : closed), enabled);
        }
        return;

    case PE_PanelMenu:
    {
        const PainterGuard guard {painter};
        const bool translucent = widget && widget->testAttribute(Qt::WA_TranslucentBackground);
        if (!translucent)
            painter->fillRect(option->rect, Design::color(Token::BgRaised));
        drawBox(painter, option->rect, (translucent ? Design::Size::RADIUS_PANEL : 0), Design::color(Token::BgRaised), Design::color(Token::BorderControl));
        return;
    }

    case PE_FrameMenu:
        return;

    case PE_PanelTipLabel:
    {
        const PainterGuard guard {painter};
        drawBox(painter, option->rect, Design::Size::RADIUS_CONTROL, Design::color(Token::TextPrimary, false));
        return;
    }

    case PE_PanelStatusBar:
    case PE_FrameStatusBarItem:
        return;

    case PE_IndicatorToolBarSeparator:
        painter->fillRect(QRect(option->rect.center().x(), (option->rect.top() + 6), 1, (option->rect.height() - 12)), Design::color(Token::BorderDefault));
        return;

    case PE_IndicatorArrowDown:
        drawChevron(painter, option->rect, u"chevron-down"_s, enabled);
        return;
    case PE_IndicatorArrowUp:
        drawChevron(painter, option->rect, u"chevron-up"_s, enabled);
        return;
    case PE_IndicatorArrowLeft:
        drawChevron(painter, option->rect, u"chevron-left"_s, enabled);
        return;
    case PE_IndicatorArrowRight:
        drawChevron(painter, option->rect, u"chevron-right"_s, enabled);
        return;

    case PE_IndicatorHeaderArrow:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option); header && (header->sortIndicator != QStyleOptionHeader::None))
            drawChevron(painter, option->rect, ((header->sortIndicator == QStyleOptionHeader::SortUp) ? u"chevron-up"_s : u"chevron-down"_s));
        return;

    default:
        break;
    }

    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void DesignStyle::drawControl(const ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const bool enabled = option->state.testFlag(State_Enabled);

    switch (element)
    {
    case CE_PushButton:
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option))
        {
            proxy()->drawPrimitive(PE_PanelButtonCommand, button, painter, widget);
            QStyleOptionButton labelOption = *button;
            const int padding = buttonPadding(buttonKind(widget, option));
            labelOption.rect = button->text.isEmpty() ? button->rect : button->rect.adjusted(padding, 0, -padding, 0);
            proxy()->drawControl(CE_PushButtonLabel, &labelOption, painter, widget);
            if (showsKeyboardFocus(option))
            {
                const QString kind = buttonKind(widget, option);
                drawFocusRing(painter, option->rect, ((kind == u"disclosure") ? Design::Size::RADIUS_CONTROL : (option->rect.height() / 2.0)));
                // The ring alone cannot be seen on a filled button
                if ((kind == u"primary") || (kind == u"danger"))
                    drawBox(painter, QRectF(option->rect).adjusted(2, 2, -2, -2), ((option->rect.height() / 2.0) - 2), {}, Design::color(Token::TextOnFill), 2);
            }
            return;
        }
        break;

    case CE_PushButtonLabel:
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option))
        {
            const PainterGuard guard {painter};
            const QString kind = buttonKind(widget, option);
            const bool filled = isFilledKind(kind);
            if (!enabled)
                painter->setOpacity(filled ? 0.8 : 0.45);
            const bool isSecondary = (kind == u"quiet") || ((kind == u"disclosure") && option->state.testFlag(State_MouseOver)) || ((kind == u"tab") && !option->state.testFlag(State_On));
            const QColor color = Design::color(filled ? Token::TextOnFill : isSecondary ? Token::TextSecondary : Token::TextPrimary);

            painter->setFont(Design::font((kind == u"quiet") ? Design::TextStyle::Body : Design::TextStyle::BodyMedium));
            const QFontMetrics metrics = painter->fontMetrics();
            const bool hasIcon = !button->icon.isNull();
            const bool hasMenu = hasChevron(kind, button);
            const int extra = (hasIcon ? Design::Size::ICON : 0) + (hasMenu ? Design::Size::ICON : 0)
                    + ((hasIcon && !button->text.isEmpty()) ? BUTTON_SPACING : 0) + ((hasMenu && !button->text.isEmpty()) ? BUTTON_SPACING : 0);
            const int flags = Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine
                    | (styleHint(SH_UnderlineShortcut, option, widget) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic);
            const int textWidth = metrics.size(flags, button->text).width();
            const int total = textWidth + extra;
            QRect rect = alignedRect(option->direction, Qt::AlignCenter, {qMin(total, option->rect.width()), option->rect.height()}, option->rect);
            const bool ltr = (option->direction == Qt::LeftToRight);

            const auto takeIcon = [&rect](const bool fromLeft) -> QRect
            {
                const int size = Design::Size::ICON;
                const QRect result {(fromLeft ? rect.left() : (rect.right() - size + 1)), (rect.top() + ((rect.height() - size) / 2)), size, size};
                if (fromLeft)
                    rect.setLeft(rect.left() + size + BUTTON_SPACING);
                else
                    rect.setRight(rect.right() - size - BUTTON_SPACING);
                return result;
            };

            if (hasIcon)
            {
                const QRect iconRect = takeIcon(ltr);
                const QString name = button->icon.name();
                if (filled && QFile::exists(u":/icons/design/" + name + u".svg"))
                    Design::paintIcon(painter, iconRect, name, color);
                else
                    button->icon.paint(painter, iconRect, Qt::AlignCenter, (enabled ? QIcon::Normal : QIcon::Disabled));
            }
            if (hasMenu)
                Design::paintIcon(painter, takeIcon(!ltr), ((kind == u"disclosure") && option->state.testFlag(State_On)) ? u"chevron-up"_s : u"chevron-down"_s, (filled ? color : Design::color(Token::TextSecondary)));

            painter->setPen(color);
            painter->drawText(rect, (flags | Qt::AlignHCenter | Qt::TextDontClip), button->text);
            return;
        }
        break;

    case CE_CheckBox:
    case CE_RadioButton:
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option))
        {
            const bool isRadio = (element == CE_RadioButton);
            QStyleOptionButton subOption = *button;
            subOption.rect = subElementRect((isRadio ? SE_RadioButtonIndicator : SE_CheckBoxIndicator), option, widget);
            proxy()->drawPrimitive((isRadio ? PE_IndicatorRadioButton : PE_IndicatorCheckBox), &subOption, painter, widget);
            subOption.rect = subElementRect((isRadio ? SE_RadioButtonContents : SE_CheckBoxContents), option, widget);
            proxy()->drawControl((isRadio ? CE_RadioButtonLabel : CE_CheckBoxLabel), &subOption, painter, widget);
            return;
        }
        break;

    case CE_FocusFrame:
        // The ring around a check box is larger than the check box itself
        if (const auto *frame = qobject_cast<const QFocusFrame *>(widget); frame && frame->widget())
        {
            const QWidget *button = frame->widget();
            const bool isRadio = qobject_cast<const QRadioButton *>(button);
            QStyleOptionButton buttonOption;
            buttonOption.initFrom(button);
            const QRectF ring = QRectF(subElementRect((isRadio ? SE_RadioButtonIndicator : SE_CheckBoxIndicator), &buttonOption, button))
                    .translated(frame->mapFromGlobal(button->mapToGlobal(QPoint()))).adjusted(-FOCUS_RING_ROOM, -FOCUS_RING_ROOM, FOCUS_RING_ROOM, FOCUS_RING_ROOM);
            drawFocusRing(painter, ring, (isRadio || button->property("switch").toBool()) ? (ring.height() / 2) : 7);
        }
        return;

    case CE_ComboBoxLabel:
        if (const auto *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option); combo && !combo->editable)
        {
            painter->save();
            QRect rect = subControlRect(CC_ComboBox, combo, SC_ComboBoxEditField, widget);
            if (!combo->currentIcon.isNull())
            {
                const QRect iconRect = alignedRect(option->direction, (Qt::AlignLeft | Qt::AlignVCenter), {Design::Size::ICON, Design::Size::ICON}, rect);
                combo->currentIcon.paint(painter, iconRect);
                if (option->direction == Qt::LeftToRight)
                    rect.setLeft(iconRect.right() + BUTTON_SPACING);
                else
                    rect.setRight(iconRect.left() - BUTTON_SPACING);
            }
            painter->setPen(option->palette.color((enabled ? QPalette::Normal : QPalette::Disabled), QPalette::Text));
            const QString text = option->fontMetrics.elidedText(combo->currentText, Qt::ElideRight, rect.width());
            painter->drawText(rect, static_cast<int>(visualAlignment(option->direction, Qt::AlignLeft) | Qt::AlignVCenter), text);
            painter->restore();
            return;
        }
        break;

    case CE_TabBarTabShape:
    {
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
        if (!tab)
            break;
        const PainterGuard guard {painter};
        const QRectF rect = QRectF(option->rect).adjusted(0, 2, -2, -2);
        if (option->state.testFlag(State_Selected))
            drawBox(painter, rect, (qMin(rect.height(), rect.width()) / 2), Design::color(Token::BgNavSelected));
        else if (enabled && option->state.testFlag(State_MouseOver))
            drawBox(painter, rect, (qMin(rect.height(), rect.width()) / 2), Design::color(Token::BgHover));
        if (option->state.testFlags(State_HasFocus | State_Selected) && option->state.testFlag(State_KeyboardFocusChange))
            drawFocusRing(painter, rect, (rect.height() / 2));
        return;
    }

    case CE_TabBarTabLabel:
        if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option))
        {
            QStyleOptionTab tabOption = *tab;
            tabOption.state &= ~State_HasFocus;
            const Token token = option->state.testFlag(State_Selected) ? Token::TextPrimary : Token::TextSecondary;
            tabOption.palette.setColor(QPalette::WindowText, Design::color(token));
            tabOption.rect.adjust(0, 0, -2, 0);
            painter->save();
            painter->setFont(Design::font(Design::TextStyle::BodyMedium));
            QProxyStyle::drawControl(element, &tabOption, painter, widget);
            painter->restore();
            return;
        }
        break;

    case CE_ItemViewItem:
        if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option))
        {
            // The selection of a list is pale, so its text keeps the normal color
            QStyleOptionViewItem itemOption {*item};
            for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled})
                itemOption.palette.setColor(group, QPalette::HighlightedText, item->palette.color(group, QPalette::Text));
            QProxyStyle::drawControl(element, &itemOption, painter, widget);
            return;
        }
        break;

    case CE_Header:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option); header && (header->orientation == Qt::Horizontal))
        {
            proxy()->drawControl(CE_HeaderSection, option, painter, widget);
            QStyleOptionHeaderV2 partOption;
            if (const auto *headerV2 = qstyleoption_cast<const QStyleOptionHeaderV2 *>(option))
                partOption = *headerV2;
            else
                static_cast<QStyleOptionHeader &>(partOption) = *header;
            partOption.rect = proxy()->subElementRect(SE_HeaderLabel, option, widget);
            proxy()->drawControl(CE_HeaderLabel, &partOption, painter, widget);
            if (header->sortIndicator != QStyleOptionHeader::None)
            {
                partOption.rect = proxy()->subElementRect(SE_HeaderArrow, option, widget);
                proxy()->drawPrimitive(PE_IndicatorHeaderArrow, &partOption, painter, widget);
            }
            return;
        }
        break;

    case CE_HeaderSection:
        painter->fillRect(option->rect, option->palette.color(QPalette::Base));
        if (option->state.testFlag(State_Enabled) && option->state.testFlag(State_MouseOver) && option->state.testFlag(State_Raised))
        {
            const PainterGuard guard {painter};
            drawBox(painter, QRectF(option->rect).adjusted(2, 2, -2, -2), Design::Size::RADIUS_CONTROL, Design::color(Token::BgHover));
        }
        return;

    case CE_HeaderEmptyArea:
        painter->fillRect(option->rect, option->palette.color(QPalette::Base));
        return;

    case CE_HeaderLabel:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option))
        {
            painter->save();
            painter->setFont(Design::font(Design::TextStyle::Caption));
            painter->setPen(Design::color(Token::TextSecondary));
            const QRect rect = option->rect;
            const QString text = painter->fontMetrics().elidedText(header->text, Qt::ElideRight, rect.width());
            painter->drawText(rect, static_cast<int>(visualAlignment(option->direction, header->textAlignment) | Qt::AlignVCenter), text);
            painter->restore();
            return;
        }
        break;

    case CE_MenuEmptyArea:
    case CE_MenuTearoff:
        return;

    case CE_MenuItem:
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option))
        {
            const PainterGuard guard {painter};
            if (item->menuItemType == QStyleOptionMenuItem::Separator)
            {
                if (!item->text.isEmpty())
                {
                    painter->setFont(Design::font(Design::TextStyle::Caption));
                    painter->setPen(Design::color(Token::TextSecondary));
                    painter->drawText(option->rect.adjusted(8, 0, -8, 0), static_cast<int>(Qt::AlignVCenter | visualAlignment(option->direction, Qt::AlignLeft)), item->text);
                    return;
                }
                painter->fillRect(QRect((option->rect.left() - MENU_PADDING), option->rect.center().y(), (option->rect.width() + (2 * MENU_PADDING)), 1), Design::color(Token::BorderDefault));
                return;
            }

            if (enabled && option->state.testFlag(State_Selected))
                drawBox(painter, option->rect, Design::Size::RADIUS_CONTROL, Design::color(Token::BgHover));
            if (!enabled)
                painter->setOpacity(0.45);

            const bool danger = item->menuItemType != QStyleOptionMenuItem::Separator && widget && !item->text.isEmpty() && (item->text.section(u'\t', 0, 0) == widget->property("dangerText").toString());
            const QColor textColor = Design::color(danger ? Token::StatusError : Token::TextPrimary);
            const QRect inner = option->rect.adjusted(8, 0, -8, 0);
            const auto place = [option, &inner](const QRect &rect) { return visualRect(option->direction, inner, rect); };

            const int iconColumn = (item->maxIconWidth > 0) ? (MENU_ICON_SPACE - 4) : 0;
            const QRect iconRect = place({inner.left(), (inner.top() + ((inner.height() - Design::Size::ICON) / 2)), Design::Size::ICON, Design::Size::ICON});
            const QRect endRect = place({(inner.right() - Design::Size::ICON + 1), (inner.top() + ((inner.height() - Design::Size::ICON) / 2)), Design::Size::ICON, Design::Size::ICON});
            const bool isCheckable = (item->checkType != QStyleOptionMenuItem::NotCheckable);
            if (isCheckable && option->state.testFlag(State_NoChange))
                Design::paintIcon(painter, endRect, u"minus"_s, textColor);
            else if (isCheckable && item->checked)
                Design::paintIcon(painter, endRect, u"check"_s, textColor);
            if (!item->icon.isNull())
            {
                if (danger)
                    Design::paintIcon(painter, iconRect, item->icon.name(), textColor);
                else
                    item->icon.paint(painter, iconRect, Qt::AlignCenter, (enabled ? QIcon::Normal : QIcon::Disabled));
            }

            painter->setFont((item->menuItemType == QStyleOptionMenuItem::DefaultItem) ? Design::font(Design::TextStyle::BodyMedium) : item->font);
            QString text = item->text;
            QString shortcut;
            if (const qsizetype tab = text.indexOf(u'\t'); tab >= 0)
            {
                shortcut = text.mid(tab + 1);
                text = text.left(tab);
            }
            const int mnemonic = styleHint(SH_UnderlineShortcut, option, widget) ? Qt::TextShowMnemonic : Qt::TextHideMnemonic;
            const QRect textRect = place(inner.adjusted(iconColumn, 0, 0, 0));
            painter->setPen(textColor);
            painter->drawText(textRect, static_cast<int>(Qt::AlignVCenter | Qt::TextSingleLine | visualAlignment(option->direction, Qt::AlignLeft)) | mnemonic, text);

            if (item->menuItemType == QStyleOptionMenuItem::SubMenu)
            {
                Design::paintIcon(painter, endRect, ((option->direction == Qt::LeftToRight) ? u"chevron-right"_s : u"chevron-left"_s), Design::color(Token::TextSecondary));
            }
            else if (!shortcut.isEmpty())
            {
                painter->setFont(Design::font(Design::TextStyle::Caption));
                painter->setPen(Design::color(Token::TextSecondary));
                const QRect shortcutRect = place(inner.adjusted(iconColumn, 0, (isCheckable ? -MENU_ICON_SPACE : 0), 0));
                painter->drawText(shortcutRect, static_cast<int>(Qt::AlignVCenter | Qt::TextSingleLine | visualAlignment(option->direction, Qt::AlignRight)), shortcut);
            }
            return;
        }
        break;

    case CE_MenuBarEmptyArea:
        painter->fillRect(option->rect, Design::color(Token::BgApp));
        return;

    case CE_MenuBarItem:
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option))
        {
            const PainterGuard guard {painter};
            painter->fillRect(option->rect, Design::color(Token::BgApp));
            if (option->state.testFlag(State_Selected))
                drawBox(painter, option->rect, Design::Size::RADIUS_CONTROL, Design::color(Token::BgNavSelected));
            painter->setPen(Design::color(Token::TextPrimary));
            painter->drawText(option->rect, (Qt::AlignCenter | Qt::TextSingleLine | Qt::TextShowMnemonic), item->text);
            return;
        }
        break;

    case CE_ProgressBar:
        if (const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option))
        {
            const QRect labelRect = bar->textVisible ? subElementRect(SE_ProgressBarLabel, option, widget) : QRect();
            QRectF track = option->rect;
            if (bar->textVisible)
                track.setRight(labelRect.left() - 8);
            track = QRectF(track.left(), (track.center().y() - 2), track.width(), 4);
            const int range = bar->maximum - bar->minimum;
            // The amount of work is not known: show an empty track, never a made up value
            const qreal ratio = (range > 0) ? (static_cast<qreal>(bar->progress - bar->minimum) / range) : 0;
            drawProgress(painter, track, ratio, Design::color(Token::ProgressFill));
            if (bar->textVisible)
            {
                painter->setPen(Design::color(Token::TextPrimary));
                painter->drawText(labelRect, (Qt::AlignVCenter | Qt::AlignRight), bar->text);
            }
            return;
        }
        break;

    case CE_ShapedFrame:
        if (const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option)
            ; frame && ((frame->frameShape == QFrame::HLine) || (frame->frameShape == QFrame::VLine)))
        {
            QRect line = frame->rect;
            if (frame->frameShape == QFrame::HLine)
                line = QRect(line.left(), line.center().y(), line.width(), 1);
            else
                line = QRect(line.center().x(), line.top(), 1, line.height());
            painter->fillRect(line, Design::color(Token::BorderDefault));
            return;
        }
        break;

    case CE_Splitter:
    {
        const bool active = option->state.testFlag(State_MouseOver) || option->state.testFlag(State_Sunken);
        // `QSplitterHandle` gives its splitter as the widget
        const bool isPlain = widget && widget->property("plain").toBool();
        if (isPlain && !active)
            return;
        const QColor color = Design::color(active ? Token::BorderFocus : Token::BorderDefault);
        const QRect rect = option->rect;
        if (option->state.testFlag(State_Horizontal))
            painter->fillRect(QRect(rect.center().x(), rect.top(), 1, rect.height()), color);
        else
            painter->fillRect(QRect(rect.left(), rect.center().y(), rect.width(), 1), color);
        return;
    }

    case CE_ToolBar:
        painter->fillRect(option->rect, Design::color(Token::BgSurface));
        return;

    default:
        break;
    }

    QProxyStyle::drawControl(element, option, painter, widget);
}

void DesignStyle::drawComplexControl(const ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    const bool enabled = option->state.testFlag(State_Enabled);

    switch (control)
    {
    case CC_ComboBox:
        if (const auto *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option))
        {
            const PainterGuard guard {painter};
            if (combo->frame)
                drawField(painter, option, widget);
            drawChevron(painter, subControlRect(control, option, SC_ComboBoxArrow, widget), u"chevron-up-down"_s, enabled);
            return;
        }
        break;

    case CC_SpinBox:
        if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option))
        {
            const PainterGuard guard {painter};
            if (spin->frame)
                drawField(painter, option, widget);
            if (spin->buttonSymbols == QAbstractSpinBox::NoButtons)
                return;

            const auto drawStep = [&](const SubControl subControl, const QString &name, const QAbstractSpinBox::StepEnabledFlag step)
            {
                const QRect rect = subControlRect(control, option, subControl, widget);
                if (option->activeSubControls.testFlag(subControl) && option->state.testFlag(State_MouseOver))
                    drawBox(painter, QRectF(rect).adjusted(2, 1, -2, -1), 3, Design::color(Token::BgHover));
                painter->save();
                painter->setClipRect(rect);
                drawChevron(painter, rect, name, (enabled && spin->stepEnabled.testFlag(step)));
                painter->restore();
            };
            drawStep(SC_SpinBoxUp, u"chevron-up"_s, QAbstractSpinBox::StepUpEnabled);
            drawStep(SC_SpinBoxDown, u"chevron-down"_s, QAbstractSpinBox::StepDownEnabled);
            return;
        }
        break;

    case CC_ScrollBar:
        if (qstyleoption_cast<const QStyleOptionSlider *>(option))
        {
            const PainterGuard guard {painter};
            const bool active = option->state.testFlag(State_MouseOver) || option->state.testFlag(State_Sunken);
            QRectF rect = subControlRect(control, option, SC_ScrollBarSlider, widget);
            if (rect.isEmpty() || !enabled)
                return;
            const qreal inset = active ? 2 : 3;
            rect.adjust(inset, inset, -inset, -inset);
            QColor color = Design::color(Token::BorderField);
            color.setAlphaF(active ? 0.8f : 0.45f);
            drawBox(painter, rect, (qMin(rect.width(), rect.height()) / 2), color);
            return;
        }
        break;

    case CC_Slider:
        if (const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option); slider && (slider->orientation == Qt::Horizontal))
        {
            const PainterGuard guard {painter};
            const QRectF handle = subControlRect(control, option, SC_SliderHandle, widget);
            const QRectF track {static_cast<qreal>(option->rect.left()), (option->rect.center().y() - 1.5), static_cast<qreal>(option->rect.width()), 4};
            const qreal ratio = (handle.center().x() - track.left()) / track.width();
            drawProgress(painter, track, (slider->upsideDown ? (1 - ratio) : ratio), Design::color(enabled ? Token::BgFill : Token::BorderField));
            const QRectF knob {(handle.center().x() - 8), (track.center().y() - 8), 16, 16};
            drawBox(painter, knob, 8, Design::color(Token::BgRaised), Design::color(enabled ? Token::BgFill : Token::BorderField), 2);
            if (showsKeyboardFocus(option))
                drawFocusRing(painter, knob.adjusted(-3, -3, 3, 3), 11);
            return;
        }
        break;

    case CC_GroupBox:
        if (const auto *group = qstyleoption_cast<const QStyleOptionGroupBox *>(option))
        {
            if (group->subControls.testFlag(SC_GroupBoxFrame) && !group->features.testFlag(QStyleOptionFrame::Flat))
            {
                QStyleOptionFrame frame;
                frame.QStyleOption::operator=(*group);
                frame.rect = subControlRect(control, option, SC_GroupBoxFrame, widget);
                proxy()->drawPrimitive(PE_FrameGroupBox, &frame, painter, widget);
            }

            if (group->subControls.testFlag(SC_GroupBoxLabel) && !group->text.isEmpty())
            {
                painter->save();
                painter->setFont(Design::font(Design::TextStyle::Section));
                painter->setPen(option->palette.color((enabled ? QPalette::Normal : QPalette::Disabled), QPalette::WindowText));
                painter->drawText(subControlRect(control, option, SC_GroupBoxLabel, widget)
                        , static_cast<int>(Qt::AlignVCenter | Qt::TextShowMnemonic | visualAlignment(option->direction, Qt::AlignLeft)), group->text);
                painter->restore();
            }

            if (group->subControls.testFlag(SC_GroupBoxCheckBox))
            {
                QStyleOptionButton box;
                box.QStyleOption::operator=(*group);
                box.rect = subControlRect(control, option, SC_GroupBoxCheckBox, widget);
                proxy()->drawPrimitive(PE_IndicatorCheckBox, &box, painter, nullptr);
                if (showsKeyboardFocus(option))
                    drawFocusRing(painter, QRectF(box.rect).adjusted(-3, -3, 3, 3), 7);
            }
            return;
        }
        break;

    case CC_ToolButton:
        if (const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option))
        {
            QStyleOption panel = *option;
            if (!button->state.testFlag(State_AutoRaise))
            {
                const PainterGuard guard {painter};
                drawBox(painter, option->rect, (qMin(option->rect.width(), option->rect.height()) / 2.0), Design::color(Token::BgRaised), Design::color(Token::BorderControl));
            }
            proxy()->drawPrimitive(PE_PanelButtonTool, &panel, painter, widget);

            QStyleOptionToolButton label = *button;
            if (button->features.testFlag(QStyleOptionToolButton::HasMenu) && !button->features.testFlag(QStyleOptionToolButton::MenuButtonPopup))
                label.features &= ~QStyleOptionToolButton::HasMenu;
            label.rect = subControlRect(control, option, SC_ToolButton, widget).adjusted(4, 0, -4, 0);
            label.font = Design::font(Design::TextStyle::BodyMedium);
            QProxyStyle::drawControl(CE_ToolButtonLabel, &label, painter, widget);
            if (button->features.testFlag(QStyleOptionToolButton::MenuButtonPopup))
                drawChevron(painter, subControlRect(control, option, SC_ToolButtonMenu, widget), u"chevron-down"_s, enabled);
            if (showsKeyboardFocus(option))
                drawFocusRing(painter, option->rect, (qMin(option->rect.width(), option->rect.height()) / 2.0));
            return;
        }
        break;

    default:
        break;
    }

    QProxyStyle::drawComplexControl(control, option, painter, widget);
}

int DesignStyle::pixelMetric(const PixelMetric metric, const QStyleOption *option, const QWidget *widget) const
{
    switch (metric)
    {
    case PM_ButtonShiftHorizontal:
    case PM_ButtonShiftVertical:
    case PM_TabBarTabShiftHorizontal:
    case PM_TabBarTabShiftVertical:
    case PM_ButtonDefaultIndicator:
    case PM_TabBarBaseHeight:
    case PM_TabBarBaseOverlap:
    case PM_MenuPanelWidth:
    case PM_ScrollView_ScrollBarSpacing:
    case PM_ToolBarFrameWidth:
        return 0;
    case PM_FocusFrameHMargin:
    case PM_FocusFrameVMargin:
        return FOCUS_RING_ROOM;
    case PM_IndicatorWidth:
        return (widget && widget->property("switch").toBool()) ? SWITCH_WIDTH : CHECK_SIZE;
    case PM_IndicatorHeight:
        return (widget && widget->property("switch").toBool()) ? SWITCH_HEIGHT : CHECK_SIZE;
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return CHECK_SIZE;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return 8;
    case PM_MenuHMargin:
    case PM_MenuVMargin:
        return MENU_PADDING;
    case PM_ScrollBarExtent:
        return 12;
    case PM_ScrollBarSliderMin:
        return 32;
    case PM_SplitterWidth:
        return 7;
    case PM_SmallIconSize:
    case PM_ButtonIconSize:
    case PM_ToolBarIconSize:
    case PM_ListViewIconSize:
    case PM_TabBarIconSize:
    case PM_LineEditIconSize:
        return Design::Size::ICON;
    case PM_MessageBoxIconSize:
        return 24;
    case PM_LayoutHorizontalSpacing:
    case PM_LayoutVerticalSpacing:
        return 8;
    case PM_LayoutLeftMargin:
    case PM_LayoutRightMargin:
    case PM_LayoutTopMargin:
    case PM_LayoutBottomMargin:
        return (widget && widget->isWindow()) ? 20 : 12;
    case PM_TabBarTabHSpace:
        return 22;
    case PM_TabBarTabVSpace:
        return 12;
    case PM_HeaderMargin:
        return 8;
    case PM_TreeViewIndentation:
        return 20;
    case PM_ToolTipLabelFrameWidth:
        return 6;
    default:
        break;
    }

    return QProxyStyle::pixelMetric(metric, option, widget);
}

int DesignStyle::styleHint(const StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const
{
    switch (hint)
    {
    case SH_Menu_MouseTracking:
    case SH_MenuBar_MouseTracking:
    case SH_ComboBox_ListMouseTracking:
        return 1;
    case SH_ComboBox_Popup:
        return 0;
    case SH_FocusFrame_AboveWidget:
        // Otherwise the parent of the widget cuts off the ring
        return 1;
    case SH_FocusFrame_Mask:
        // The ring is smaller than the widget, so nothing may be cut out
        return 0;
    case SH_UnderlineShortcut:
        // The shortcuts work everywhere, but only the menus show them
        return (qobject_cast<const QMenu *>(widget) || qobject_cast<const QMenuBar *>(widget)) ? 1 : 0;
    case SH_ComboBox_AllowWheelScrolling:
        return 0;
    case SH_DialogButtonLayout:
        // The main button is the last one
        return QDialogButtonBox::GnomeLayout;
    case SH_EtchDisabledText:
    case SH_DitherDisabledText:
    case SH_DialogButtonBox_ButtonsHaveIcons:
        return 0;
    case SH_ToolTip_WakeUpDelay:
        return 800;
    case SH_Widget_Animation_Duration:
        return Design::duration(Design::Motion::Quick);
    case SH_ItemView_ShowDecorationSelected:
        return 1;
    case SH_Header_ArrowAlignment:
        return Qt::AlignRight | Qt::AlignVCenter;
    case SH_GroupBox_TextLabelVerticalAlignment:
        return Qt::AlignTop;
    case SH_Menu_Mask:
    case SH_ToolTip_Mask:
        return 0;
    default:
        break;
    }

    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

QSize DesignStyle::sizeFromContents(const ContentsType type, const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    switch (type)
    {
    case CT_PushButton:
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option))
        {
            const QFontMetrics metrics {Design::font(Design::TextStyle::BodyMedium)};
            int width = 0;
            if (!button->text.isEmpty())
                width += metrics.size(Qt::TextShowMnemonic, button->text).width() + 1;
            if (!button->icon.isNull())
                width += Design::Size::ICON + (button->text.isEmpty() ? 0 : BUTTON_SPACING);
            const QString kind = buttonKind(widget, option);
            if (hasChevron(kind, button))
                width += Design::Size::ICON + (button->text.isEmpty() ? 0 : BUTTON_SPACING);
            width += button->text.isEmpty() ? (Design::Size::CONTROL - Design::Size::ICON) : (2 * buttonPadding(kind));
            return {qMax(width, Design::Size::CONTROL), Design::Size::CONTROL};
        }
        break;

    case CT_ToolButton:
    {
        const QSize size = contentsSize + QSize(12, 6);
        return {qMax(size.width(), Design::Size::CONTROL), qMax(size.height(), Design::Size::CONTROL)};
    }

    case CT_LineEdit:
        return {contentsSize.width(), Design::Size::CONTROL};

    case CT_ComboBox:
        return {(contentsSize.width() + (2 * FIELD_PADDING) + Design::Size::ICON + 4), Design::Size::CONTROL};

    case CT_SpinBox:
        return {(contentsSize.width() + FIELD_PADDING + 24), Design::Size::CONTROL};

    case CT_CheckBox:
    case CT_RadioButton:
    {
        QSize size = QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
        size.setHeight(qMax(size.height(), 24));
        return size;
    }

    case CT_MenuItem:
        if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option))
        {
            if (item->menuItemType == QStyleOptionMenuItem::Separator)
                return item->text.isEmpty() ? QSize(10, 9) : QSize((contentsSize.width() + 16), 26);

            const int iconColumn = (item->maxIconWidth > 0) ? (MENU_ICON_SPACE - 4) : 0;
            const qsizetype tab = item->text.indexOf(u'\t');
            const QFontMetrics metrics {item->font};
            int width = metrics.size((Qt::TextSingleLine | Qt::TextShowMnemonic), ((tab >= 0) ? item->text.left(tab) : item->text)).width() + iconColumn + 16;
            if (tab >= 0)
                width += QFontMetrics(Design::font(Design::TextStyle::Caption)).horizontalAdvance(item->text.mid(tab + 1)) + 24;
            if ((item->menuItemType == QStyleOptionMenuItem::SubMenu) || (item->checkType != QStyleOptionMenuItem::NotCheckable))
                width += Design::Size::ICON + 16;
            return {qMax(width, 160), Design::Size::CONTROL};
        }
        break;

    case CT_MenuBarItem:
        return contentsSize + QSize(16, 8);

    case CT_HeaderSection:
    {
        QSize size = QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
        size.setHeight(qMax(size.height(), Design::Size::CONTROL));
        return size;
    }

    case CT_ItemViewItem:
    {
        QSize size = QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
        size.setHeight(qMax(size.height(), Design::Size::CONTROL));
        return size;
    }

    case CT_TabBarTab:
    {
        QSize size = contentsSize;
        if (const QTabBar *bar = tabBar(widget); bar && ((bar->shape() == QTabBar::RoundedNorth) || (bar->shape() == QTabBar::RoundedSouth)))
            size.setHeight(Design::Size::CONTROL + 4);
        return size;
    }

    case CT_ProgressBar:
        return {contentsSize.width(), 20};

    default:
        break;
    }

    return QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
}

QRect DesignStyle::subElementRect(const SubElement element, const QStyleOption *option, const QWidget *widget) const
{
    switch (element)
    {
    case SE_LineEditContents:
    {
        const bool framed = hasFieldFrame(widget);
        const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
        if (!framed || !frame || (frame->lineWidth <= 0))
            return option->rect.adjusted(0, 0, 0, 0);
        return option->rect.adjusted((FIELD_PADDING - 2), 1, -(FIELD_PADDING - 2), -1);
    }

    case SE_ProgressBarGroove:
    case SE_ProgressBarContents:
        return option->rect;

    case SE_ProgressBarLabel:
    {
        const QRect rect = option->rect;
        const int width = option->fontMetrics.horizontalAdvance(u"100.0%"_s);
        return visualRect(option->direction, rect, {(rect.right() - width + 1), rect.top(), width, rect.height()});
    }

    case SE_PushButtonFocusRect:
        return option->rect;

    case SE_HeaderArrow:
    case SE_HeaderLabel:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option); header && (header->orientation == Qt::Horizontal))
        {
            const int margin = pixelMetric(PM_HeaderMargin, option, widget);
            const QRect rect = option->rect.adjusted(margin, 0, -margin, 0);
            const int arrowSize = 12;
            if (element == SE_HeaderArrow)
                return visualRect(option->direction, option->rect, {(rect.right() - arrowSize + 1), (rect.center().y() - (arrowSize / 2) + 1), arrowSize, arrowSize});
            const bool hasArrow = (header->sortIndicator != QStyleOptionHeader::None);
            return visualRect(option->direction, option->rect, rect.adjusted(0, 0, (hasArrow ? -(arrowSize + 2) : 0), 0));
        }
        break;

    case SE_TabBarTabText:
        // Qt measures the text of a tab with another font weight, so it can need a bit more room
        return QProxyStyle::subElementRect(element, option, widget).adjusted(-4, 0, 4, 0);

    case SE_CheckBoxClickRect:
    case SE_RadioButtonClickRect:
        // The whole row can be clicked, not only the small box
        return option->rect;

    default:
        break;
    }

    return QProxyStyle::subElementRect(element, option, widget);
}

QRect DesignStyle::subControlRect(const ComplexControl control, const QStyleOptionComplex *option, const SubControl subControl, const QWidget *widget) const
{
    const QRect rect = option->rect;

    switch (control)
    {
    case CC_ComboBox:
        switch (subControl)
        {
        case SC_ComboBoxArrow:
            return visualRect(option->direction, rect, {(rect.right() - 26), rect.top(), 26, rect.height()});
        case SC_ComboBoxEditField:
            return visualRect(option->direction, rect, rect.adjusted(FIELD_PADDING, 1, -26, -1));
        case SC_ComboBoxListBoxPopup:
            return rect.adjusted(0, 4, 0, 4);
        default:
            return rect;
        }

    case CC_SpinBox:
        if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option))
        {
            const bool hasButtons = (spin->buttonSymbols != QAbstractSpinBox::NoButtons);
            const int half = rect.height() / 2;
            switch (subControl)
            {
            case SC_SpinBoxUp:
                return hasButtons ? visualRect(option->direction, rect, {(rect.right() - 24), (rect.top() + 1), 24, (half - 1)}) : QRect();
            case SC_SpinBoxDown:
                return hasButtons ? visualRect(option->direction, rect, {(rect.right() - 24), (rect.top() + half), 24, (half - 1)}) : QRect();
            case SC_SpinBoxEditField:
                return visualRect(option->direction, rect, rect.adjusted((FIELD_PADDING - 2), 1, (hasButtons ? -24 : -FIELD_PADDING), -1));
            default:
                return rect;
            }
        }
        break;

    case CC_ScrollBar:
        if (const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option))
        {
            // No arrow buttons
            const bool horizontal = (slider->orientation == Qt::Horizontal);
            const int length = horizontal ? rect.width() : rect.height();
            const int range = slider->maximum - slider->minimum;
            int sliderLength = length;
            if (range > 0)
            {
                sliderLength = static_cast<int>((static_cast<qint64>(slider->pageStep) * length) / (static_cast<qint64>(range) + slider->pageStep));
                sliderLength = qBound(qMin(proxy()->pixelMetric(PM_ScrollBarSliderMin, option, widget), length), sliderLength, length);
            }
            const int start = sliderPositionFromValue(slider->minimum, slider->maximum, slider->sliderPosition, (length - sliderLength), slider->upsideDown);
            const auto part = [&](const int from, const int size)
            {
                return visualRect(option->direction, rect, (horizontal
                        ? QRect((rect.left() + from), rect.top(), size, rect.height())
                        : QRect(rect.left(), (rect.top() + from), rect.width(), size)));
            };
            switch (subControl)
            {
            case SC_ScrollBarSlider:
                return part(start, sliderLength);
            case SC_ScrollBarSubPage:
                return part(0, start);
            case SC_ScrollBarAddPage:
                return part((start + sliderLength), (length - start - sliderLength));
            case SC_ScrollBarGroove:
                return rect;
            default:
                return {};
            }
        }
        break;

    case CC_GroupBox:
        if (const auto *group = qstyleoption_cast<const QStyleOptionGroupBox *>(option))
        {
            const bool hasTitle = !group->text.isEmpty() || group->subControls.testFlag(SC_GroupBoxCheckBox);
            const int titleHeight = hasTitle ? 28 : 0;
            const bool checkable = group->subControls.testFlag(SC_GroupBoxCheckBox);
            switch (subControl)
            {
            case SC_GroupBoxFrame:
                return rect.adjusted(0, titleHeight, 0, 0);
            case SC_GroupBoxContents:
                return rect.adjusted(1, (titleHeight + 1), -1, -1);
            case SC_GroupBoxCheckBox:
                return visualRect(option->direction, rect, {(rect.left() + 4), (rect.top() + ((titleHeight - CHECK_SIZE) / 2)), CHECK_SIZE, CHECK_SIZE});
            case SC_GroupBoxLabel:
            {
                const int left = checkable ? (4 + CHECK_SIZE + 8) : 2;
                const int width = QFontMetrics(Design::font(Design::TextStyle::Section)).size(Qt::TextShowMnemonic, group->text).width() + 2;
                return visualRect(option->direction, rect, {(rect.left() + left), rect.top(), qMin(width, (rect.width() - left)), titleHeight});
            }
            default:
                break;
            }
        }
        break;

    default:
        break;
    }

    return QProxyStyle::subControlRect(control, option, subControl, widget);
}

QIcon DesignStyle::standardIcon(const StandardPixmap standardIcon, const QStyleOption *option, const QWidget *widget) const
{
    switch (standardIcon)
    {
    case SP_MessageBoxInformation:
        return Design::icon(u"info-circle"_s, Token::TextLink);
    case SP_MessageBoxQuestion:
        return Design::icon(u"info-circle"_s, Token::TextSecondary);
    case SP_MessageBoxWarning:
        return Design::icon(u"warning"_s, Token::StatusWarning);
    case SP_MessageBoxCritical:
        return Design::icon(u"error-circle"_s, Token::StatusError);
    case SP_LineEditClearButton:
        return Design::icon(u"close"_s);
    case SP_ToolBarHorizontalExtensionButton:
        return Design::icon(u"more"_s);
    case SP_DirIcon:
    case SP_DirClosedIcon:
        return Design::icon(u"folder"_s);
    case SP_DirOpenIcon:
        return Design::icon(u"folder-open"_s);
    case SP_FileIcon:
        return Design::icon(u"file"_s);
    default:
        break;
    }

    return QProxyStyle::standardIcon(standardIcon, option, widget);
}
