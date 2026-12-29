/*
 * Bittorrent Client using Qt and libtorrent.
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

#include "downloadfromurldialog.h"

#include <QClipboard>
#include <QFileInfo>
#include <QKeyEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QStringView>

#include "base/net/downloadmanager.h"
#include "design/dialogframe.h"
#include "ui_downloadfromurldialog.h"
#include "utils.h"

#define SETTINGS_KEY(name) u"DownloadFromURLDialog/" name

namespace
{
    bool isDownloadable(const QString &str)
    {
        return (Net::DownloadManager::hasSupportedScheme(str)
            || str.startsWith(u"magnet:", Qt::CaseInsensitive)
#ifdef QBT_USES_LIBTORRENT2
            || ((str.size() == 64) && !str.contains(QRegularExpression(u"[^0-9A-Fa-f]"_s))) // v2 hex-encoded SHA-256 info-hash
#endif
            || ((str.size() == 40) && !str.contains(QRegularExpression(u"[^0-9A-Fa-f]"_s))) // v1 hex-encoded SHA-1 info-hash
            || ((str.size() == 32) && !str.contains(QRegularExpression(u"[^2-7A-Za-z]"_s)))); // v1 Base32 encoded SHA-1 info-hash
    }
}

DownloadFromURLDialog::DownloadFromURLDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::DownloadFromURLDialog)
    , m_storeDialogSize(SETTINGS_KEY(u"FrameSize"_s))
{
    m_ui->setupUi(this);

    m_frame = new DialogFrame(this);
    m_ui->linksError->setField(m_ui->textUrls);

    m_ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Download"));
    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &DownloadFromURLDialog::onSubmit);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_ui->dropArea, &DropArea::browseRequested, this, [this]
    {
        emit browseRequested();
    });
    connect(m_ui->dropArea, &DropArea::filesDropped, this, [this](const QStringList &paths)
    {
        emit urlsReadyToBeDownloaded(paths);
        if (links().isEmpty())
            accept();
    });

    // A long link has no spaces
    m_ui->textUrls->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);

    // Paste clipboard if there is an URL in it
    const QString clipboardText = qApp->clipboard()->text();
    const QList<QStringView> clipboardList = QStringView(clipboardText).split(u'\n');

    // show urls in the original order as from the clipboard
    QStringList urls;
    urls.reserve(clipboardList.size());

    for (QStringView url : clipboardList)
    {
        url = url.trimmed();

        if (url.isEmpty())
            continue;

        if (const QString urlString = url.toString(); isDownloadable(urlString))
            urls << urlString;
    }

    if (!urls.isEmpty())
    {
        m_ui->textUrls->setText(urls.join(u'\n') + u"\n");
        m_ui->textUrls->moveCursor(QTextCursor::End);
        m_ui->buttonBox->button(QDialogButtonBox::Ok)->setFocus();
    }

    connect(m_ui->textUrls, &QTextEdit::textChanged, this, &DownloadFromURLDialog::updateState);
    updateState();

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        m_frame->resize(dialogSize);
}

DownloadFromURLDialog::~DownloadFromURLDialog()
{
    m_storeDialogSize = m_frame->size();
    delete m_ui;
}

bool DownloadFromURLDialog::hasLinks() const
{
    return !links().isEmpty();
}

QStringList DownloadFromURLDialog::links() const
{
    const QString plainText = m_ui->textUrls->toPlainText();

    // process urls in the original order as from the widget
    QStringList urlList;
    for (QStringView url : asConst(QStringView(plainText).split(u'\n')))
    {
        url = url.trimmed();
        if (!url.isEmpty() && !urlList.contains(url))
            urlList.append(url.toString());
    }

    return urlList;
}

void DownloadFromURLDialog::updateState()
{
    // The message goes away while the user corrects the links
    m_ui->linksError->setText({});
    m_ui->labelHint->show();
    m_ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(!links().isEmpty());
}

void DownloadFromURLDialog::onSubmit()
{
    const QStringList urlList = links();
    if (urlList.isEmpty())
        return;

    const QStringList lines = m_ui->textUrls->toPlainText().split(u'\n');
    for (qsizetype i = 0; i < lines.size(); ++i)
    {
        const QString line = lines[i].trimmed();
        if (line.isEmpty() || isDownloadable(line) || QFileInfo::exists(line))
            continue;

        // The dialog stays open, so that nothing has to be typed again
        m_ui->linksError->setText(tr("Line %1 is not a torrent link.").arg(i + 1));
        m_ui->labelHint->hide();
        m_ui->textUrls->setFocus();
        return;
    }

    emit urlsReadyToBeDownloaded(urlList);
    accept();
}

void DownloadFromURLDialog::keyPressEvent(QKeyEvent *event)
{
    if ((event->modifiers() == Qt::ControlModifier) && (event->key() == Qt::Key_Return))
    {
        onSubmit();
        return;
    }

    QDialog::keyPressEvent(event);
}
