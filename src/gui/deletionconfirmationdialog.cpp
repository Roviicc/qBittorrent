/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2024-2026  Vladimir Golovnev <glassez@yandex.ru>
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

#include "deletionconfirmationdialog.h"

#include <QPushButton>
#include <QSet>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/utils/misc.h"
#include "design/dialogframe.h"
#include "utils.h"

using namespace Qt::Literals::StringLiterals;

DeletionConfirmationDialog::DeletionConfirmationDialog(QWidget *parent, const QList<BitTorrent::Torrent *> &torrents, const bool defaultDeleteFiles)
    : QDialog(parent)
    , m_ui {new Ui::DeletionConfirmationDialog}
{
    Q_ASSERT(!torrents.isEmpty());

    m_ui->setupUi(this);

    if (torrents.size() == 1)
        m_ui->label->setText(tr("Are you sure you want to remove '%1' from the transfer list?", "Are you sure you want to remove 'ubuntu-linux-iso' from the transfer list?").arg(torrents.first()->name().toHtmlEscaped()));
    else
        m_ui->label->setText(tr("Are you sure you want to remove these %1 torrents from the transfer list?", "Are you sure you want to remove these 5 torrents from the transfer list?").arg(QString::number(torrents.size())));

    qint64 contentSize = 0;
    QSet<Path> folders;
    for (const BitTorrent::Torrent *torrent : torrents)
    {
        contentSize += torrent->completedSize();
        folders.insert(torrent->actualStorageLocation());
    }
    const QString size = Utils::Misc::friendlyUnit(contentSize);
    m_ui->contentLabel->setText((folders.size() == 1)
            ? tr("This deletes %1 in %2.", "This deletes 2.1 GiB in /home/user/Downloads.").arg(size, Utils::Gui::breakableName(folders.cbegin()->toString()))
            : tr("This deletes %1 in %2 folders.", "This deletes 2.1 GiB in 3 folders.").arg(size, QString::number(folders.size())));

    m_ui->checkRemoveContent->setChecked(defaultDeleteFiles || Preferences::instance()->removeTorrentContent());
    connect(m_ui->checkRemoveContent, &QCheckBox::toggled, this, &DeletionConfirmationDialog::updateState);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, [this]
    {
        if (m_ui->checkRemember->isChecked())
            Preferences::instance()->setRemoveTorrentContent(m_ui->checkRemoveContent->isChecked());
        accept();
    });
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *frame = new DialogFrame(this);
    frame->setCloseButtonVisible(false);
    updateState();
    m_ui->buttonBox->button(QDialogButtonBox::Cancel)->setFocus();
}

void DeletionConfirmationDialog::updateState()
{
    const bool isContentRemoved = m_ui->checkRemoveContent->isChecked();
    m_ui->contentLabel->setVisible(isContentRemoved);
    QPushButton *button = m_ui->buttonBox->button(QDialogButtonBox::Ok);
    button->setText(isContentRemoved ? tr("Remove torrent and content") : tr("Remove torrent"));
    button->setProperty("kind", (isContentRemoved ? u"danger"_s : u"primary"_s));
    button->update();
}

DeletionConfirmationDialog::~DeletionConfirmationDialog()
{
    delete m_ui;
}

bool DeletionConfirmationDialog::isRemoveContentSelected() const
{
    return m_ui->checkRemoveContent->isChecked();
}
