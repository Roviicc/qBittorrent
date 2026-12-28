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

#include "problemswidget.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/global.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"

namespace
{
    const int ROW_PADDING = 16;

    class ProblemRow final : public QWidget
    {
    public:
        using QWidget::QWidget;

    private:
        void paintEvent([[maybe_unused]] QPaintEvent *event) override
        {
            QPainter painter {this};
            const int x = isRightToLeft() ? (width() - ROW_PADDING - Design::Size::ICON) : ROW_PADDING;
            Design::paintIcon(&painter, QRect(x, ((height() - Design::Size::ICON) / 2), Design::Size::ICON, Design::Size::ICON)
                    , u"error-circle"_s, Design::color(Design::Token::StatusError));
            painter.fillRect(QRect(0, (height() - 1), width(), 1), Design::color(Design::Token::BorderDefault));
        }
    };

    QString timeText(const qint64 timestamp)
    {
        const QDateTime dateTime = QDateTime::fromSecsSinceEpoch(timestamp);
        const QLocale locale = QLocale::system();
        return (dateTime.date() == QDate::currentDate())
                ? locale.toString(dateTime.time(), QLocale::ShortFormat)
                : locale.toString(dateTime, QLocale::ShortFormat);
    }
}

ProblemsWidget::ProblemsWidget(QWidget *parent)
    : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWidgetResizable(true);

    auto *content = new QWidget;
    m_layout = new QVBoxLayout(content);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    setWidget(content);
    content->setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);

    connect(Logger::instance(), &Logger::problemsChanged, this, &ProblemsWidget::updateRows);
    updateRows();
}

QString ProblemsWidget::titleOf(const Log::Problem &problem)
{
    switch (problem.type)
    {
    case Log::ProblemType::MoveFailed:
        return tr("Could not move “%1”.").arg(problem.subject);
    case Log::ProblemType::DeleteFailed:
        return tr("Some files of “%1” were not deleted.").arg(problem.subject);
    case Log::ProblemType::EmailFailed:
        return tr("Email was not sent.");
    case Log::ProblemType::ProgramFailed:
        return tr("External program did not run.");
    case Log::ProblemType::RestoreFailed:
        return problem.subject.isEmpty() ? tr("A torrent could not be restored.") : tr("“%1” could not be restored.").arg(problem.subject);
    }
    return {};
}

QString ProblemsWidget::textOf(const Log::Problem &problem)
{
    // Messages of the system come with and without a full stop
    QString reason = problem.reason.trimmed();
    if (!reason.isEmpty() && !reason.endsWith(u'.') && (problem.type != Log::ProblemType::ProgramFailed))
        reason += u'.';

    QString text;
    switch (problem.type)
    {
    case Log::ProblemType::MoveFailed:
        text = tr("The files are still in %1.").arg(problem.path.toString());
        break;
    case Log::ProblemType::DeleteFailed:
        text = tr("They are still in %1.").arg(problem.path.toString());
        break;
    case Log::ProblemType::EmailFailed:
        break;
    case Log::ProblemType::ProgramFailed:
        text = problem.path.toString();
        break;
    case Log::ProblemType::RestoreFailed:
        text = tr("Add the torrent again.");
        break;
    }

    if (reason.isEmpty() || text.isEmpty())
        return reason + text;
    return reason + ((problem.type == Log::ProblemType::ProgramFailed) ? u": "_s : u" "_s) + text;
}

void ProblemsWidget::updateRows()
{
    while (QLayoutItem *item = m_layout->takeAt(0))
    {
        if (QWidget *row = item->widget())
        {
            row->hide();
            // The button that was clicked can be a part of this row
            row->deleteLater();
        }
        delete item;
    }

    const QList<Log::Problem> problems = Logger::instance()->problems();
    for (auto iter = problems.crbegin(); iter != problems.crend(); ++iter)
        m_layout->addWidget(createRow(*iter));
    m_layout->addStretch(1);
}

QWidget *ProblemsWidget::createRow(const Log::Problem &problem)
{
    auto *row = new ProblemRow;

    auto *titleLabel = new QLabel(titleOf(problem));
    titleLabel->setFont(Design::font(Design::TextStyle::BodyMedium));
    auto *textLabel = new QLabel(textOf(problem));
    textLabel->setProperty("textStyle", u"caption"_s);
    for (QLabel *label : {titleLabel, textLabel})
    {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    auto *timeLabel = new QLabel(timeText(problem.timestamp));
    timeLabel->setProperty("textStyle", u"caption"_s);

    auto *textLayout = new QVBoxLayout;
    textLayout->setSpacing(2);
    textLayout->addWidget(titleLabel);
    textLayout->addWidget(textLabel);

    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins((ROW_PADDING + Design::Size::ICON + 12), 12, ROW_PADDING, 13);
    layout->setSpacing(12);
    layout->addLayout(textLayout, 1);
    layout->addWidget(timeLabel);

    const auto addButton = [this, layout, &problem](const QString &text, const auto signal)
    {
        auto *button = new QPushButton(text);
        button->setAccessibleDescription(titleOf(problem));
        connect(button, &QPushButton::clicked, this, [this, problem, signal] { emit (this->*signal)(problem); });
        layout->addWidget(button);
    };
    switch (problem.type)
    {
    case Log::ProblemType::MoveFailed:
        if (BitTorrent::Session::instance()->getTorrent(BitTorrent::TorrentID::fromString(problem.torrentID)))
            addButton(tr("Set location..."), &ProblemsWidget::setLocationRequested);
        break;
    case Log::ProblemType::DeleteFailed:
        addButton(tr("Open destination folder"), &ProblemsWidget::openFolderRequested);
        break;
    case Log::ProblemType::EmailFailed:
    case Log::ProblemType::ProgramFailed:
        addButton(tr("Options"), &ProblemsWidget::openOptionsRequested);
        break;
    case Log::ProblemType::RestoreFailed:
        addButton(tr("Add torrent"), &ProblemsWidget::addTorrentRequested);
        break;
    }

    return row;
}
