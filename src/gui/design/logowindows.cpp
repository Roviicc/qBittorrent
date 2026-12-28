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

#include "logowindows.h"

#include <chrono>

#include <QCloseEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "base/global.h"
#include "gui/uithememanager.h"
#include "designtokens.h"
#include "feedback.h"

using namespace std::chrono_literals;

using Design::Token;

namespace
{
    const int LOGO_SIZE = 48;
    const int COLUMN_WIDTH = 320;
    const int PANEL_MARGIN = 8;
    const QSize DEFAULT_SIZE {914, 563};
    const QSize MINIMUM_SIZE {400, 320};
    const auto SHOW_DELAY = 1000ms;

    // The same panel as in the main window, so nothing jumps when it opens
    void paintBackground(QWidget *widget)
    {
        QPainter painter {widget};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(widget->rect(), Design::color(Token::BgApp));
        painter.setPen(Design::color(Token::BorderDefault));
        painter.setBrush(Design::color(Token::BgSurface));
        const QRectF panel = QRectF(widget->rect()).adjusted((PANEL_MARGIN + 0.5), (PANEL_MARGIN + 0.5), -(PANEL_MARGIN + 0.5), -(PANEL_MARGIN + 0.5));
        painter.drawRoundedRect(panel, Design::Size::RADIUS_PANEL, Design::Size::RADIUS_PANEL);
    }

    QVBoxLayout *createColumn(QWidget *window, const QString &title)
    {
        window->setWindowTitle(u"qBittorrent"_s);
        window->setWindowIcon(UIThemeManager::instance()->getIcon(u"qbittorrent"_s));
        window->setMinimumSize(MINIMUM_SIZE);
        window->resize(DEFAULT_SIZE);

        auto *logo = new QLabel(window);
        logo->setPixmap(UIThemeManager::instance()->getScaledPixmap(u"qbittorrent-tray"_s, LOGO_SIZE));
        logo->setAlignment(Qt::AlignCenter);

        auto *titleLabel = new QLabel(title, window);
        titleLabel->setFont(Design::font(Design::TextStyle::DialogTitle));
        titleLabel->setAlignment(Qt::AlignCenter);

        auto *column = new QWidget(window);
        column->setFixedWidth(COLUMN_WIDTH);
        auto *layout = new QVBoxLayout(column);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(logo);
        layout->addSpacing(16);
        layout->addWidget(titleLabel);
        layout->addSpacing(16);

        auto *windowLayout = new QVBoxLayout(window);
        windowLayout->setContentsMargins(PANEL_MARGIN, PANEL_MARGIN, PANEL_MARGIN, PANEL_MARGIN);
        windowLayout->addWidget(column, 0, Qt::AlignCenter);
        return layout;
    }
}

StartupWindow::StartupWindow(QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_progressBar {new QProgressBar(this)}
    , m_showTimer {new QTimer(this)}
{
    QVBoxLayout *layout = createColumn(this, tr("Loading torrents..."));

    m_progressBar->setRange(0, 100);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedSize(40, 4);
    m_progressBar->setAccessibleName(tr("Loading torrents..."));
    layout->addWidget(m_progressBar, 0, Qt::AlignHCenter);
    layout->addSpacing(16);

    auto *exitButton = new QPushButton(tr("Exit"), this);
    layout->addWidget(exitButton, 0, Qt::AlignHCenter);
    connect(exitButton, &QAbstractButton::clicked, this, &StartupWindow::canceled);

    m_showTimer->setSingleShot(true);
    connect(m_showTimer, &QTimer::timeout, this, &QWidget::show);
}

void StartupWindow::setValue(const int percent)
{
    m_progressBar->setValue(percent);
}

void StartupWindow::showDelayed()
{
    m_showTimer->start(SHOW_DELAY);
}

void StartupWindow::closeEvent(QCloseEvent *event)
{
    QWidget::closeEvent(event);
    if (event->isAccepted())
        emit canceled();
}

void StartupWindow::showEvent(QShowEvent *event)
{
    m_showTimer->stop();
    QWidget::showEvent(event);
}

void StartupWindow::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    paintBackground(this);
}

UnlockDialog::UnlockDialog(const std::function<bool (const QString &)> &verify, QWidget *parent)
    : QDialog(parent, Qt::Window)
    , m_verify {verify}
    , m_passwordEdit {new QLineEdit(this)}
    , m_error {new FieldError(this)}
{
    QVBoxLayout *layout = createColumn(this, tr("UI lock password"));

    auto *label = new QLabel(tr("Please type the UI lock password:"), this);
    label->setFont(Design::font(Design::TextStyle::CaptionMedium));
    label->setBuddy(m_passwordEdit);
    layout->addWidget(label);
    layout->addSpacing(6);

    m_passwordEdit->setEchoMode(QLineEdit::Password);
    layout->addWidget(m_passwordEdit);
    m_error->setField(m_passwordEdit);
    layout->addWidget(m_error);
    layout->addSpacing(16);
    connect(m_passwordEdit, &QLineEdit::textEdited, this, [this] { m_error->setText({}); });

    auto *unlockButton = new QPushButton(tr("Unlock"), this);
    unlockButton->setProperty("kind", u"primary"_s);
    unlockButton->setDefault(true);
    layout->addWidget(unlockButton, 0, Qt::AlignTrailing);
    connect(unlockButton, &QAbstractButton::clicked, this, &UnlockDialog::accept);

    m_passwordEdit->setFocus();
}

void UnlockDialog::accept()
{
    if (m_verify(m_passwordEdit->text()))
    {
        QDialog::accept();
        return;
    }

    m_error->setText(tr("The password is invalid"));
    m_passwordEdit->setFocus();
    m_passwordEdit->selectAll();
}

void UnlockDialog::paintEvent([[maybe_unused]] QPaintEvent *event)
{
    paintBackground(this);
}
