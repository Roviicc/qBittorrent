/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015 The qBittorrent project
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
 *
 */

#include "stacktracedialog.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QPushButton>
#include <QString>
#include <QSysInfo>

#include "base/utils/misc.h"
#include "base/version.h"
#include "design/dialogframe.h"
#include "ui_stacktracedialog.h"
#include "uithememanager.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    const int DIALOG_WIDTH = 576;
}

StacktraceDialog::StacktraceDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::StacktraceDialog)
{
    m_ui->setupUi(this);

    // The application can also crash before the icons are ready
    if (const auto *themeManager = UIThemeManager::instance())
        setWindowIcon(themeManager->getIcon(u"qbittorrent"_s));

    // The same texts are printed to the terminal
    setWindowTitle(QCoreApplication::translate("signalHandler", "qBittorrent has crashed"));
    m_ui->labelReport->setText(QCoreApplication::translate("signalHandler", "Please file a bug report at %1 and provide the following information:")
        .arg(u"<a href=\"%1\">%1</a>"_s.arg(QStringLiteral(QBT_BUG_REPORT_URL))));

    m_ui->detailsText->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_ui->detailsButton->setContent(m_ui->detailsText);
    m_ui->detailsButton->setExpanded(false);

    auto *copyButton = m_ui->buttonBox->addButton(tr("Copy details"), QDialogButtonBox::AcceptRole);
    copyButton->setDefault(true);
    connect(copyButton, &QAbstractButton::clicked, this, &StacktraceDialog::copyDetails);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *frame = new DialogFrame(this);
    frame->addFooterWidget(m_ui->labelCopied);
    frame->setFixedWidth(DIALOG_WIDTH);
    m_ui->labelCopied->hide();
    copyButton->setFocus();
}

StacktraceDialog::~StacktraceDialog()
{
    delete m_ui;
}

void StacktraceDialog::setText(const QString &signalName, const QString &stacktrace)
{
    // try not to call signal-unsafe functions

    // Not translated, because it is for the bug report
    const QString details = QStringLiteral(
        "qBittorrent version: " QBT_VERSION " %1\n"
        "Libtorrent version: %2\n"
        "Qt version: %3\n"
        "Boost version: %4\n"
        "OpenSSL version: %5\n"
        "zlib version: %6\n"
        "OS version: %7\n\n"
        "Caught signal: %8\n"
        "```\n%9\n```\n")
            .arg(QSysInfo::buildCpuArchitecture()
                 , Utils::Misc::libtorrentVersionString()
                 , Utils::Misc::qtVersionString()
                 , Utils::Misc::boostVersionString()
                 , Utils::Misc::opensslVersionString()
                 , Utils::Misc::zlibVersionString()
                 , Utils::Misc::osName()
                 , signalName
                 , stacktrace);

    m_ui->detailsText->setPlainText(details);
}

void StacktraceDialog::copyDetails()
{
    // On some systems the copied text is lost when the application ends, so the message stays
    QGuiApplication::clipboard()->setText(m_ui->detailsText->toPlainText());
    m_ui->labelCopied->show();
}
