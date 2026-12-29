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

#include "searchpluginsourcedialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QPushButton>

#include "base/global.h"
#include "base/net/downloadmanager.h"
#include "gui/design/dialogframe.h"
#include "ui_searchpluginsourcedialog.h"

SearchPluginSourceDialog::SearchPluginSourceDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::SearchPluginSourceDialog}
{
    m_ui->setupUi(this);

    QPushButton *installButton = m_ui->buttonBox->button(QDialogButtonBox::Ok);
    installButton->setText(tr("Install"));
    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &SearchPluginSourceDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_ui->urlError->setField(m_ui->lineEditURL);
    connect(m_ui->lineEditURL, &QLineEdit::textChanged, this, [this] { m_ui->urlError->setText({}); });
    connect(m_ui->urlButton, &QAbstractButton::toggled, this, [this](const bool checked)
    {
        m_ui->urlError->setText({});
        m_ui->lineEditURL->setEnabled(checked);
    });

    const QString clipboardText = qApp->clipboard()->text().trimmed();
    if (Net::DownloadManager::hasSupportedScheme(clipboardText) && clipboardText.endsWith(u".py"))
        m_ui->lineEditURL->setText(clipboardText);
    m_ui->lineEditURL->setPlaceholderText(u"https://"_s);
    m_ui->lineEditURL->setFocus();

    new DialogFrame(this);
}

SearchPluginSourceDialog::~SearchPluginSourceDialog()
{
    delete m_ui;
}

void SearchPluginSourceDialog::accept()
{
    if (m_ui->localButton->isChecked())
    {
        const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Select search plugins"), QDir::homePath()
                , (tr("qBittorrent search plugin") + u" (*.py)"));
        if (paths.isEmpty())
            return;

        emit installRequested(paths);
        QDialog::accept();
        return;
    }

    const QString url = m_ui->lineEditURL->text().trimmed();
    if (!Net::DownloadManager::hasSupportedScheme(url) || !url.endsWith(u".py"))
    {
        m_ui->urlError->setText(tr("The link doesn't seem to point to a search engine plugin."));
        m_ui->lineEditURL->setFocus();
        return;
    }

    emit installRequested({url});
    QDialog::accept();
}
