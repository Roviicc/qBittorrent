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


#include "dialogframe.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QGridLayout>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <QWindow>
#include <qdrawutil.h>

#include "base/global.h"
#include "designicons.h"
#include "designtokens.h"
#include "windowsupport.h"

using Design::Token;

namespace
{
    // Room for the shadow around the dialog
    const QMargins SHADOW_MARGINS {48, 32, 48, 64};
    const int SLIDE_DISTANCE = 8;
    const int RESIZE_BORDER = 6;
    const int MESSAGE_WIDTH_MIN = 280;
    const int MESSAGE_WIDTH_MAX = 400;

    struct ShadowLayer
    {
        int offset = 0;
        int blur = 0;
        qreal opacity = 0;
    };

    void blurLine(uchar *data, const int count, const int stride, const int radius, QList<uchar> &buffer)
    {
        int sum = 0;
        for (int i = -radius; i <= radius; ++i)
            sum += data[std::clamp(i, 0, (count - 1)) * stride];
        for (int i = 0; i < count; ++i)
        {
            buffer[i] = static_cast<uchar>(sum / ((2 * radius) + 1));
            sum += data[std::min((i + radius + 1), (count - 1)) * stride];
            sum -= data[std::max((i - radius), 0) * stride];
        }
        for (int i = 0; i < count; ++i)
            data[i * stride] = buffer[i];
    }

    // The corners and edges of the shadow. The middle is stretched to the size of the dialog.
    QPixmap shadowPixmap()
    {
        const QString key = u"DialogShadow"_s;
        QPixmap result;
        if (QPixmapCache::find(key, &result))
            return result;

        const int inner = 2 * 80;
        const QSize size = QSize(inner, inner).grownBy(SHADOW_MARGINS);
        QImage image {size, QImage::Format_ARGB32_Premultiplied};
        image.fill(Qt::transparent);
        QPainter painter {&image};

        for (const ShadowLayer &layer : {ShadowLayer {16, 48, 0.2}, ShadowLayer {2, 6, 0.08}})
        {
            QImage mask {size, QImage::Format_Alpha8};
            mask.fill(0);
            {
                QPainter maskPainter {&mask};
                maskPainter.setRenderHint(QPainter::Antialiasing);
                maskPainter.setPen(Qt::NoPen);
                maskPainter.setBrush(Qt::black);
                maskPainter.drawRoundedRect(QRect(SHADOW_MARGINS.left(), (SHADOW_MARGINS.top() + layer.offset), inner, inner)
                        , Design::Size::RADIUS_DIALOG, Design::Size::RADIUS_DIALOG);
            }

            // Three box filters look like a Gaussian one
            const int radius = std::max(1, (layer.blur / 4));
            QList<uchar> buffer (std::max(size.width(), size.height()));
            for (int pass = 0; pass < 3; ++pass)
            {
                for (int y = 0; y < size.height(); ++y)
                    blurLine(mask.scanLine(y), size.width(), 1, radius, buffer);
                for (int x = 0; x < size.width(); ++x)
                    blurLine((mask.bits() + x), size.height(), static_cast<int>(mask.bytesPerLine()), radius, buffer);
            }

            painter.setOpacity(layer.opacity);
            painter.drawImage(0, 0, mask);
        }
        painter.end();

        result = QPixmap::fromImage(image);
        QPixmapCache::insert(key, result);
        return result;
    }

    QWidget *createLine(QWidget *parent)
    {
        auto *line = new QWidget(parent);
        line->setFixedHeight(1);
        line->setAutoFillBackground(true);
        line->setBackgroundRole(QPalette::Mid);
        return line;
    }

    // Finds the button box in the layout and takes it out
    QDialogButtonBox *takeButtonBox(QLayout *layout)
    {
        for (int i = 0; i < layout->count(); ++i)
        {
            QLayoutItem *item = layout->itemAt(i);
            if (auto *box = qobject_cast<QDialogButtonBox *>(item->widget()))
            {
                delete layout->takeAt(i);
                return box;
            }
            if (item->layout())
            {
                if (QDialogButtonBox *box = takeButtonBox(item->layout()))
                    return box;
            }
        }
        return nullptr;
    }
}

// The visible part of the dialog
class DialogSurface final : public QWidget
{
public:
    explicit DialogSurface(const bool isRounded, QWidget *parent)
        : QWidget(parent)
        , m_isRounded {isRounded}
    {
    }

private:
    void paintEvent([[maybe_unused]] QPaintEvent *event) override
    {
        QPainter painter {this};
        if (!m_isRounded)
        {
            painter.fillRect(rect(), Design::color(Token::BgSurface));
            return;
        }

        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Design::color(Token::BorderDefault));
        painter.setBrush(Design::color(Token::BgSurface));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Design::Size::RADIUS_DIALOG, Design::Size::RADIUS_DIALOG);
    }

    const bool m_isRounded;
};

// Darkens the window behind the dialog. After the dialog is closed it fades out together with its last picture.
class DialogBackdrop final : public QWidget
{
public:
    DialogBackdrop(QWidget *host, const int radius)
        : QWidget(host)
        , m_radius {radius}
    {
        setGeometry(host->rect());
        host->installEventFilter(this);

        connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value)
        {
            m_opacity = value.toReal();
            update();
        });
        connect(&m_animation, &QVariantAnimation::finished, this, [this]
        {
            if (m_isLeaving)
                deleteLater();
        });

        raise();
        show();
        fade(1, Design::Motion::Gentle, Design::enterCurve());
    }

    // Dialogs that are open at the same time share one backdrop
    static DialogBackdrop *acquire(QWidget *host, const int radius)
    {
        for (QObject *child : asConst(host->children()))
        {
            if (auto *backdrop = dynamic_cast<DialogBackdrop *>(child); backdrop && !backdrop->m_isLeaving)
            {
                ++backdrop->m_users;
                return backdrop;
            }
        }
        return new DialogBackdrop(host, radius);
    }

    void release(const QPixmap &picture, const QPoint &globalPos)
    {
        if (--m_users > 0)
            return;

        if (Design::isMotionReduced())
        {
            hide();
            deleteLater();
            return;
        }

        m_isLeaving = true;
        m_picture = picture;
        m_picturePos = mapFromGlobal(globalPos);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        fade(0, Design::Motion::Base, Design::exitCurve());
    }

private:
    void fade(const qreal target, const Design::Motion motion, const QEasingCurve &curve)
    {
        m_animation.stop();
        m_animation.setStartValue(m_opacity);
        m_animation.setEndValue(target);
        m_animation.setEasingCurve(curve);
        m_animation.setDuration(Design::duration(motion));
        m_animation.start();
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            setGeometry(parentWidget()->rect());
        return QWidget::eventFilter(object, event);
    }

    void paintEvent([[maybe_unused]] QPaintEvent *event) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setOpacity(m_opacity);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Design::color(Token::BgOverlay));
        if (m_radius > 0)
            painter.drawRoundedRect(rect(), m_radius, m_radius);
        else
            painter.drawRect(rect());

        if (!m_picture.isNull())
            painter.drawPixmap(m_picturePos, m_picture);
    }

    const int m_radius;
    qreal m_opacity = 0;
    bool m_isLeaving = false;
    int m_users = 1;
    QPixmap m_picture;
    QPoint m_picturePos;
    QVariantAnimation m_animation;
};

void DialogFrame::prepareMessageBox(QMessageBox *messageBox)
{
    if (!messageBox->parentWidget() || messageBox->testAttribute(Qt::WA_WState_Created) || !Design::hasTransparentWindows())
        return;

    messageBox->setWindowFlag(Qt::FramelessWindowHint);
    messageBox->setWindowFlag(Qt::NoDropShadowWindowHint);
    messageBox->setAttribute(Qt::WA_TranslucentBackground);
}

void DialogFrame::attachToMessageBox(QMessageBox *messageBox)
{
    const bool isPrepared = messageBox->windowFlags().testFlag(Qt::FramelessWindowHint);
    const bool needsFrame = messageBox->parentWidget() && Design::hasTransparentWindows();
    if (!messageBox->layout() || (isPrepared != needsFrame)
            || messageBox->findChild<DialogFrame *>(Qt::FindDirectChildrenOnly))
    {
        return;
    }

    if (auto *icon = messageBox->findChild<QLabel *>(u"qt_msgboxex_icon_label"_s))
        icon->hide();
    auto *grid = qobject_cast<QGridLayout *>(messageBox->layout());
    for (const QString &name : {u"qt_msgbox_label"_s, u"qt_msgbox_informativelabel"_s})
    {
        auto *original = messageBox->findChild<QLabel *>(name);
        const int index = (grid && original) ? grid->indexOf(original) : -1;
        if (index < 0)
            continue;

        // Qt switches the line breaks of its own label off again when the message box opens.
        // So another label shows the text. Long questions get more lines instead of a cut text.
        int row = 0;
        int column = 0;
        int rowSpan = 1;
        int columnSpan = 1;
        grid->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
        auto *text = new QLabel(original->text(), messageBox);
        text->setTextFormat(original->textFormat());
        text->setTextInteractionFlags(original->textInteractionFlags());
        text->setOpenExternalLinks(original->openExternalLinks());
        const int textWidth = text->fontMetrics().size(Qt::TextShowMnemonic, text->text()).width();
        text->setMinimumWidth(qBound(MESSAGE_WIDTH_MIN, qMax(textWidth, text->sizeHint().width()), MESSAGE_WIDTH_MAX));
        text->setWordWrap(true);
        grid->removeWidget(original);
        original->hide();
        grid->addWidget(text, row, column, rowSpan, columnSpan);
    }
    if (grid)
    {
        grid->setHorizontalSpacing(0);
        // The room between the icon and the text
        QLayoutItem *indentItem = grid->itemAtPosition(0, 1);
        if (QSpacerItem *spacer = indentItem ? indentItem->spacerItem() : nullptr)
            spacer->changeSize(0, 0);
    }

    // The main button must be the one that Enter presses
    QPushButton *confirmButton = nullptr;
    for (QAbstractButton *button : asConst(messageBox->buttons()))
    {
        const QMessageBox::ButtonRole role = messageBox->buttonRole(button);
        if ((role == QMessageBox::AcceptRole) || (role == QMessageBox::YesRole))
        {
            confirmButton = qobject_cast<QPushButton *>(button);
            break;
        }
    }
    if (confirmButton)
    {
        if (QPushButton *defaultButton = messageBox->defaultButton(); !defaultButton)
        {
            messageBox->setDefaultButton(confirmButton);
        }
        else if (defaultButton != confirmButton)
        {
            confirmButton->setProperty("kind", QString());
            defaultButton->setProperty("kind", u"primary"_s);
        }
    }

    auto *frame = new DialogFrame(messageBox);
    frame->setCloseButtonVisible(false);
}

DialogFrame::DialogFrame(QDialog *dialog)
    : QObject(dialog)
    , m_dialog {dialog}
    , m_isFramed {dialog->parentWidget() && Design::hasTransparentWindows()}
{
    QLayout *bodyLayout = m_dialog->layout();
    Q_ASSERT(bodyLayout);

    const QSize initialSize = m_dialog->size();
    // The field that was chosen for the first input loses the focus when it moves into the frame
    QWidget *focusWidget = m_dialog->focusWidget();
    QDialogButtonBox *buttonBox = takeButtonBox(bodyLayout);

    m_surface = new DialogSurface(m_isFramed, m_dialog);

    // Title
    m_header = new QWidget(m_surface);
    m_titleLabel = new QLabel(m_header);
    m_titleLabel->setFont(Design::font(Design::TextStyle::DialogTitle));
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_subtitleLabel = new QLabel(m_header);
    m_subtitleLabel->setForegroundRole(QPalette::PlaceholderText);
    m_subtitleLabel->setWordWrap(true);
    m_subtitleLabel->setTextFormat(Qt::PlainText);
    m_subtitleLabel->hide();
    m_closeButton = new QToolButton(m_header);
    m_closeButton->setIcon(Design::icon(u"close"_s, Token::TextPrimary));
    m_closeButton->setToolTip(QDialog::tr("Close"));
    m_closeButton->setAccessibleName(m_closeButton->toolTip());
    m_closeButton->setAutoRaise(true);
    m_closeButton->setVisible(m_isFramed);
    connect(m_closeButton, &QAbstractButton::clicked, m_dialog, &QDialog::reject);

    auto *titleLayout = new QVBoxLayout;
    titleLayout->setSpacing(4);
    titleLayout->addWidget(m_titleLabel);
    titleLayout->addWidget(m_subtitleLabel);
    auto *headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(20, 16, 12, 8);
    headerLayout->setSpacing(8);
    headerLayout->addLayout(titleLayout, 1);
    headerLayout->addWidget(m_closeButton, 0, Qt::AlignTop);

    m_headerLine = createLine(m_surface);
    m_headerLine->hide();

    // Body
    m_body = new QWidget(m_surface);
    m_body->setLayout(bodyLayout);
    bodyLayout->setContentsMargins(20, 8, 20, 20);
    // A scroll area cuts off everything outside of it, also the focus ring of the first and the last field
    if (const auto *scrollArea = (bodyLayout->count() > 0) ? qobject_cast<QScrollArea *>(bodyLayout->itemAt(0)->widget()) : nullptr
            ; scrollArea && scrollArea->widget() && scrollArea->widget()->layout())
    {
        const QMargins ringMargins {4, 0, 4, 0};
        bodyLayout->setContentsMargins(bodyLayout->contentsMargins() - ringMargins);
        QLayout *contentLayout = scrollArea->widget()->layout();
        contentLayout->setContentsMargins(contentLayout->contentsMargins() + ringMargins);
    }

    m_surfaceLayout = new QVBoxLayout(m_surface);
    m_surfaceLayout->setContentsMargins(1, 1, 1, 1);
    m_surfaceLayout->setSpacing(0);
    m_surfaceLayout->addWidget(m_header);
    m_surfaceLayout->addWidget(m_headerLine);
    m_surfaceLayout->addWidget(m_body, 1);

    // Footer
    if (buttonBox)
    {
        buttonBox->setOrientation(Qt::Horizontal);
        buttonBox->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

        m_footerLayout = new QHBoxLayout;
        m_footerLayout->setContentsMargins(20, 12, 20, 12);
        m_footerLayout->setSpacing(8);
        m_footerLayout->addWidget(buttonBox, 1);
        m_surfaceLayout->addWidget(createLine(m_surface));
        m_surfaceLayout->addLayout(m_footerLayout);
    }

    auto *layout = new QVBoxLayout(m_dialog);
    layout->setContentsMargins(m_isFramed ? SHADOW_MARGINS : QMargins());
    layout->addWidget(m_surface);
    if (focusWidget)
        focusWidget->setFocus();

    if (m_isFramed && !m_dialog->testAttribute(Qt::WA_WState_Created))
    {
        m_dialog->setWindowFlag(Qt::FramelessWindowHint);
        m_dialog->setWindowFlag(Qt::NoDropShadowWindowHint);
        m_dialog->setAttribute(Qt::WA_TranslucentBackground);
        m_dialog->setMouseTracking(true);
    }
    m_dialog->installEventFilter(this);
    m_header->installEventFilter(this);

    updateTitle();
    resize(initialSize);
}

DialogFrame::~DialogFrame()
{
    if (m_backdrop)
        m_backdrop->release({}, {});
}

void DialogFrame::setSubtitle(const QString &text)
{
    m_subtitleLabel->setText(text);
    m_subtitleLabel->setVisible(!text.isEmpty());
}

void DialogFrame::setCloseButtonVisible(const bool value)
{
    m_closeButton->setVisible(value && m_isFramed);
}

void DialogFrame::setBodyFlush()
{
    m_header->layout()->setContentsMargins(20, 16, 12, 16);
    m_headerLine->show();
    m_body->layout()->setContentsMargins(0, 0, 0, 0);
}

void DialogFrame::insertBanner(QWidget *widget)
{
    // The holder follows the banner, so a hidden banner leaves no gap
    const bool isShown = !widget->isHidden();
    m_banners.append(widget);
    auto *holder = new QWidget;
    auto *layout = new QVBoxLayout(holder);
    layout->setContentsMargins(20, 12, 20, 12);
    layout->addWidget(widget);
    holder->setVisible(isShown);
    widget->setVisible(isShown);
    widget->installEventFilter(this);
    m_surfaceLayout->insertWidget(m_surfaceLayout->indexOf(m_body), holder);
}

void DialogFrame::addFooterWidget(QWidget *widget)
{
    Q_ASSERT(m_footerLayout);
    m_footerLayout->insertWidget((m_footerLayout->count() - 1), widget);
}

QSize DialogFrame::extraSize() const
{
    return m_isFramed ? QSize(0, 0).grownBy(SHADOW_MARGINS) : QSize(0, 0);
}

QRect DialogFrame::bodyRect() const
{
    return {m_body->mapTo(m_dialog, QPoint(0, 0)), m_body->size()};
}

QSize DialogFrame::size() const
{
    return m_dialog->size() - extraSize();
}

void DialogFrame::resize(const QSize &size)
{
    m_dialog->resize(size + extraSize());
}

void DialogFrame::setFixedWidth(const int width)
{
    m_dialog->setFixedWidth(width + extraSize().width());
}

void DialogFrame::updateTitle()
{
    m_titleLabel->setText(m_dialog->windowTitle());
}

Qt::Edges DialogFrame::resizeEdges(const QPoint &pos) const
{
    if (!m_isFramed || (m_dialog->minimumSize() == m_dialog->maximumSize()))
        return {};

    const QRect outer = m_surface->geometry().adjusted(-RESIZE_BORDER, -RESIZE_BORDER, RESIZE_BORDER, RESIZE_BORDER);
    if (!outer.contains(pos) || m_surface->geometry().contains(pos))
        return {};

    Qt::Edges edges;
    if (m_dialog->minimumWidth() != m_dialog->maximumWidth())
    {
        if (pos.x() < (outer.left() + (2 * RESIZE_BORDER)))
            edges |= Qt::LeftEdge;
        else if (pos.x() > (outer.right() - (2 * RESIZE_BORDER)))
            edges |= Qt::RightEdge;
    }
    if (m_dialog->minimumHeight() != m_dialog->maximumHeight())
    {
        if (pos.y() < (outer.top() + (2 * RESIZE_BORDER)))
            edges |= Qt::TopEdge;
        else if (pos.y() > (outer.bottom() - (2 * RESIZE_BORDER)))
            edges |= Qt::BottomEdge;
    }
    return edges;
}

bool DialogFrame::eventFilter(QObject *object, QEvent *event)
{
    if (m_banners.contains(object))
    {
        if ((event->type() == QEvent::ShowToParent) || (event->type() == QEvent::HideToParent))
            static_cast<QWidget *>(object)->parentWidget()->setVisible(event->type() == QEvent::ShowToParent);
        return QObject::eventFilter(object, event);
    }

    if (object == m_header)
    {
        if (m_isFramed && (event->type() == QEvent::MouseButtonPress)
                && (static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) && m_dialog->windowHandle())
        {
            m_dialog->windowHandle()->startSystemMove();
        }
        return QObject::eventFilter(object, event);
    }

    switch (event->type())
    {
    case QEvent::WindowTitleChange:
        updateTitle();
        break;

    case QEvent::Show:
        if (!event->spontaneous())
            onShown();
        break;

    case QEvent::LayoutRequest:
        if (m_dialog->isVisible())
            QMetaObject::invokeMethod(this, &DialogFrame::fitHeight, Qt::QueuedConnection);
        break;

    case QEvent::Hide:
        if (!event->spontaneous())
            onHidden();
        break;

    case QEvent::Paint:
        if (m_isFramed)
        {
            QPainter painter {m_dialog};
            const QRect rect = m_surface->geometry().marginsAdded(SHADOW_MARGINS);
            const QMargins border = SHADOW_MARGINS + 64;
            qDrawBorderPixmap(&painter, rect, border, shadowPixmap());
        }
        break;

    case QEvent::MouseMove:
        {
            const Qt::Edges edges = resizeEdges(static_cast<QMouseEvent *>(event)->position().toPoint());
            if ((edges == (Qt::LeftEdge | Qt::TopEdge)) || (edges == (Qt::RightEdge | Qt::BottomEdge)))
                m_dialog->setCursor(Qt::SizeFDiagCursor);
            else if ((edges == (Qt::RightEdge | Qt::TopEdge)) || (edges == (Qt::LeftEdge | Qt::BottomEdge)))
                m_dialog->setCursor(Qt::SizeBDiagCursor);
            else if (edges & (Qt::LeftEdge | Qt::RightEdge))
                m_dialog->setCursor(Qt::SizeHorCursor);
            else if (edges)
                m_dialog->setCursor(Qt::SizeVerCursor);
            else
                m_dialog->unsetCursor();
        }
        break;

    case QEvent::MouseButtonPress:
        if (const Qt::Edges edges = resizeEdges(static_cast<QMouseEvent *>(event)->position().toPoint()); edges && m_dialog->windowHandle())
            m_dialog->windowHandle()->startSystemResize(edges);
        break;

    default:
        break;
    }

    return QObject::eventFilter(object, event);
}

void DialogFrame::showBackdrop()
{
    if (!m_dialog->isModal() || !m_dialog->parentWidget())
        return;

    QWidget *host = m_dialog->parentWidget()->window();
    if (!host->isVisible())
        return;

    int radius = 0;
    for (const QObject *child : host->children())
    {
        // The window behind is a dialog, too
        if (const auto *frame = qobject_cast<const DialogFrame *>(child))
        {
            host = frame->m_surface;
            radius = frame->m_isFramed ? Design::Size::RADIUS_DIALOG : 0;
            break;
        }
    }
    m_backdrop = DialogBackdrop::acquire(host, radius);
}

void DialogFrame::fitHeight()
{
    QLayout *layout = m_dialog->layout();
    const int width = m_dialog->width();
    const int neededHeight = std::max(layout->totalMinimumSize().height()
            , (layout->hasHeightForWidth() ? layout->totalMinimumHeightForWidth(width) : 0));

    // The dialog grows when a message appears. It gets smaller again only if the user has not chosen a height.
    const int height = m_dialog->height();
    if ((height < neededHeight) || ((height == m_fittedHeight) && (height > neededHeight)))
    {
        const int delta = neededHeight - height;
        m_dialog->resize(width, neededHeight);
        if (!m_dialog->isVisible())
            m_dialog->move(m_dialog->x(), (m_dialog->y() - (delta / 2)));
    }
    m_fittedHeight = neededHeight;
}

void DialogFrame::onShown()
{
    // Contents that only scroll up and down are never cut off at the side
    for (QScrollArea *scrollArea : asConst(m_dialog->findChildren<QScrollArea *>()))
    {
        if (scrollArea->widget() && (scrollArea->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff))
        {
            scrollArea->setMinimumWidth(scrollArea->widget()->minimumSizeHint().width()
                    + scrollArea->verticalScrollBar()->sizeHint().width());
        }
    }

    fitHeight();
    if (const QWidget *window = m_dialog->parentWidget() ? m_dialog->parentWidget()->window() : nullptr
            ; m_isFramed && window && window->isVisible() && !window->isMinimized())
    {
        // The shadow is not the same on all sides
        const QPoint center = window->mapToGlobal(window->rect().center());
        const QPoint offset {(SHADOW_MARGINS.left() - SHADOW_MARGINS.right()) / 2, (SHADOW_MARGINS.top() - SHADOW_MARGINS.bottom()) / 2};
        m_dialog->move(center - offset - m_dialog->rect().center());
    }

    if (!m_backdrop)
        showBackdrop();

    if (!m_isFramed || Design::isMotionReduced())
        return;

    if (!m_animation)
    {
        m_animation = new QVariantAnimation(this);
        m_animation->setStartValue(0.0);
        m_animation->setEndValue(1.0);
        m_animation->setDuration(Design::duration(Design::Motion::Gentle));
        m_animation->setEasingCurve(Design::enterCurve());
        connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value)
        {
            const qreal progress = value.toReal();
            m_dialog->setWindowOpacity(progress);
            m_surface->move(SHADOW_MARGINS.left(), (SHADOW_MARGINS.top() + qRound((1 - progress) * SLIDE_DISTANCE)));
            m_dialog->update();
        });
    }
    m_dialog->setWindowOpacity(0);
    m_animation->start();
}

void DialogFrame::onHidden()
{
    if (m_animation)
    {
        m_animation->stop();
        m_dialog->setWindowOpacity(1);
        m_surface->move(SHADOW_MARGINS.left(), SHADOW_MARGINS.top());
    }

    if (!m_backdrop)
        return;

    m_backdrop->release((m_isFramed ? m_dialog->grab() : QPixmap()), m_dialog->mapToGlobal(QPoint()));
    m_backdrop.clear();
}
