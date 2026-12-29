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


#include "settings.h"

#include <QAbstractButton>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QVBoxLayout>

#include "base/global.h"
#include "designtokens.h"

using Design::TextStyle;
using Design::Token;

namespace
{
    const int COLUMN_WIDTH = 650;
    const int ROW_HEIGHT = 48;
    const int CARD_RADIUS = 8;
    const int TEXT_AREA_HEIGHT = 124;

    // The colon belongs to a form with the labels in front of the fields
    QString withoutColon(QString text)
    {
        if (text.endsWith(u':') || text.endsWith(u'：'))
            text.chop(1);
        return text.trimmed();
    }

    QString spokenText(const QString &text)
    {
        static const QRegularExpression linkPattern {uR"(<a\s[^>]*>\(\?\)</a>)"_s};
        static const QRegularExpression mnemonicPattern {u"&(?=\\S)"_s};

        QString result = text;
        result.remove(linkPattern);
        result = Qt::mightBeRichText(result) ? QTextDocumentFragment::fromHtml(result).toPlainText() : result.remove(mnemonicPattern);
        return result.simplified();
    }

    QVBoxLayout *createCardLayout(QWidget *card)
    {
        auto *layout = new QVBoxLayout(card);
        layout->setContentsMargins(1, 1, 1, 1);
        layout->setSpacing(1);
        return layout;
    }
}

SettingRow::SettingRow(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(ROW_HEIGHT);
}

SettingRow::SettingRow(const QString &text, QWidget *field, QWidget *parent)
    : SettingRow(parent)
{
    m_nameLabel = new QLabel(text);
    m_nameLabel->setProperty("textStyle", u"field"_s);
    m_nameLabel->setWordWrap(true);
    m_nameLabel->setOpenExternalLinks(true);
    m_nameLabel->setToolTip(field->toolTip());
    m_field = field;

    auto *layout = new QHBoxLayout(this);
    layout->setSpacing(16);
    layout->addWidget(m_nameLabel, 1);
    layout->addWidget(field);
}

void SettingRow::setAvailable(const bool value)
{
    m_isAvailable = value;
    updateVisibility();
}

bool SettingRow::isAvailable() const
{
    return m_isAvailable;
}

bool SettingRow::matches(const QString &text) const
{
    for (const QLabel *label : asConst(findChildren<QLabel *>()))
    {
        if (spokenText(label->text()).contains(text, Qt::CaseInsensitive))
            return true;
    }
    for (const QPushButton *button : asConst(findChildren<QPushButton *>()))
    {
        if (spokenText(button->text()).contains(text, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

void SettingRow::setFilteredOut(const bool value)
{
    m_isFilteredOut = value;
    updateVisibility();
}

bool SettingRow::event(QEvent *event)
{
    // The form is not complete before it is shown
    if (event->type() == QEvent::Show)
    {
        initialize();
        updateNameLabel();
    }
    return QWidget::event(event);
}

bool SettingRow::eventFilter(QObject *object, QEvent *event)
{
    // The name of a setting that cannot be used is gray too
    if ((object == m_field) && (event->type() == QEvent::EnabledChange))
        updateNameLabel();
    return QWidget::eventFilter(object, event);
}

void SettingRow::mousePressEvent(QMouseEvent *event)
{
    event->setAccepted((event->button() == Qt::LeftButton) && qobject_cast<QAbstractButton *>(m_field.data()));
}

void SettingRow::mouseReleaseEvent(QMouseEvent *event)
{
    // The whole row works as the switch
    auto *button = qobject_cast<QAbstractButton *>(m_field.data());
    if (button && button->isCheckable() && (event->button() == Qt::LeftButton) && rect().contains(event->position().toPoint()))
        button->click();
}

void SettingRow::initialize()
{
    if (m_isInitialized)
        return;
    m_isInitialized = true;
    if (layout())
        layout()->setContentsMargins(16, 10, 16, 10);

    if (!m_nameLabel)
    {
        m_nameLabel = findChild<QLabel *>();
        if (!m_nameLabel)
            return;
        m_field = m_nameLabel->buddy();
    }

    m_nameLabel->setText(withoutColon(m_nameLabel->text()));
    if (!m_field)
        return;

    if (auto *textEdit = qobject_cast<QPlainTextEdit *>(m_field.data()))
    {
        textEdit->setFixedHeight(TEXT_AREA_HEIGHT);
        textEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    m_field->installEventFilter(this);
    updateNameLabel();
    if (m_field->accessibleName().isEmpty())
        m_field->setAccessibleName(spokenText(m_nameLabel->text()));
    if (m_nameLabel->toolTip().isEmpty())
        m_nameLabel->setToolTip(m_field->toolTip());
}

void SettingRow::updateNameLabel()
{
    if (m_nameLabel && m_field)
        m_nameLabel->setEnabled(m_field->isEnabledTo(this));
}

void SettingRow::updateVisibility()
{
    setVisible(m_isAvailable && !m_isFilteredOut);
}

SettingsCard::SettingsCard(QWidget *parent)
    : QWidget(parent)
{
}

void SettingsCard::addRow(QWidget *row)
{
    QLayout *cardLayout = layout() ? layout() : createCardLayout(this);
    cardLayout->addWidget(row);
}

bool SettingsCard::event(QEvent *event)
{
    if (event->type() == QEvent::LayoutRequest)
        update();
    return QWidget::event(event);
}

void SettingsCard::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Design::color(Token::BorderDefault));
    painter.setBrush(Design::color(Token::BgRaised));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), CARD_RADIUS, CARD_RADIUS);

    if (!layout())
        return;

    bool isFirst = true;
    for (int i = 0; i < layout()->count(); ++i)
    {
        const QWidget *row = layout()->itemAt(i)->widget();
        if (!row || row->isHidden())
            continue;
        if (!isFirst)
            painter.fillRect(QRect(1, (row->y() - 1), (width() - 2), 1), Design::color(Token::BorderDefault));
        isFirst = false;
    }
}

SettingsSection::SettingsSection(QWidget *parent)
    : QWidget(parent)
{
}

SettingsSection::SettingsSection(const QString &title, const QString &caption, QWidget *parent)
    : SettingsSection(parent)
{
    auto *titleLabel = new QLabel(title);
    titleLabel->setProperty("textStyle", u"section"_s);

    auto *sectionLayout = new QVBoxLayout(this);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(8);
    sectionLayout->addWidget(titleLabel);
    if (!caption.isEmpty())
    {
        auto *captionLabel = new QLabel(caption);
        captionLabel->setProperty("textStyle", u"caption"_s);
        captionLabel->setOpenExternalLinks(true);
        sectionLayout->addWidget(captionLabel);
    }
    sectionLayout->addWidget(new SettingsCard);
}

SettingsCard *SettingsSection::card() const
{
    return findChild<SettingsCard *>();
}

void SettingsSection::setAvailable(const bool value)
{
    m_isAvailable = value;
    setVisible(value);
}

int SettingsSection::setFilter(const QString &text)
{
    if (!m_isAvailable)
        return 0;

    const auto *titleLabel = findChild<QLabel *>(Qt::FindDirectChildrenOnly);
    const bool isTitleMatching = !text.isEmpty() && titleLabel && spokenText(titleLabel->text()).contains(text, Qt::CaseInsensitive);
    int count = 0;
    for (SettingRow *row : asConst(findChildren<SettingRow *>()))
    {
        const bool isMatching = text.isEmpty() || isTitleMatching || row->matches(text);
        row->setFilteredOut(!isMatching);
        if (isMatching && row->isAvailable())
            ++count;
    }
    setVisible(count > 0);
    return count;
}

bool SettingsSection::event(QEvent *event)
{
    if (event->type() == QEvent::Show)
    {
        if (auto *titleLabel = findChild<QLabel *>(Qt::FindDirectChildrenOnly))
            titleLabel->setText(withoutColon(spokenText(titleLabel->text())));
    }
    return QWidget::event(event);
}

SettingsPage::SettingsPage(QWidget *parent)
    : QScrollArea(parent)
    , m_titleLabel {new QLabel(this)}
{
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);
    m_titleLabel->setFont(Design::font(TextStyle::PageTitle));
}

void SettingsPage::setTitle(const QString &title)
{
    m_titleLabel->setText(title);
    // The panel behind the page draws the background, so that its corners stay round
    viewport()->setAutoFillBackground(false);
    if (widget())
        widget()->setAutoFillBackground(false);
    if (auto *layout = widget() ? qobject_cast<QVBoxLayout *>(widget()->layout()) : nullptr; layout && (layout->indexOf(m_titleLabel) < 0))
        layout->insertWidget(0, m_titleLabel);
}

void SettingsPage::setNarrow(const bool value)
{
    m_isNarrow = value;
    m_titleLabel->setVisible(!value);
    updateMargins();
}

int SettingsPage::setFilter(const QString &text)
{
    int count = 0;
    for (SettingsSection *section : asConst(widget()->findChildren<SettingsSection *>()))
        count += section->setFilter(text);
    return count;
}

bool SettingsPage::event(QEvent *event)
{
    if (event->type() == QEvent::Resize)
        updateMargins();
    return QScrollArea::event(event);
}

void SettingsPage::updateMargins()
{
    if (!widget() || !widget()->layout())
        return;

    const int side = qMax(16, ((width() - COLUMN_WIDTH) / 2));
    widget()->layout()->setContentsMargins(side, (m_isNarrow ? 12 : 32), side, (m_isNarrow ? 24 : 48));
}

ApplyBar::ApplyBar(QWidget *parent)
    : QWidget(parent)
    , m_cancelButton {new QPushButton(tr("Cancel"))}
    , m_applyButton {new QPushButton(tr("Apply"))}
{
    auto *label = new QLabel(tr("These settings can cut a connection. They change only after Apply."));
    label->setProperty("textStyle", u"secondary"_s);
    label->setWordWrap(true);
    m_applyButton->setProperty("kind", u"primary"_s);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 8, 16, 8);
    layout->setSpacing(8);
    layout->addWidget(label, 1);
    layout->addWidget(m_cancelButton);
    layout->addWidget(m_applyButton);

    connect(m_cancelButton, &QPushButton::clicked, this, &ApplyBar::canceled);
    connect(m_applyButton, &QPushButton::clicked, this, &ApplyBar::applied);
    setPending(false);
}

void ApplyBar::setPending(const bool value)
{
    m_cancelButton->setEnabled(value);
    m_applyButton->setEnabled(value);
}
