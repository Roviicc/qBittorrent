/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2016  Alexandr Milovantsev <dzmat@yandex.ru>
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

#include "banlistoptionsdialog.h"

#include <QHostAddress>
#include <QKeyEvent>
#include <QSortFilterProxyModel>
#include <QStringListModel>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/utils/net.h"
#include "design/dialogframe.h"
#include "design/removablerowdelegate.h"
#include "ui_banlistoptionsdialog.h"
#include "utils.h"

#define SETTINGS_KEY(name) u"BanListOptionsDialog/" name

BanListOptionsDialog::BanListOptionsDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::BanListOptionsDialog)
    , m_storeDialogSize(SETTINGS_KEY(u"FrameSize"_s))
    , m_model(new QStringListModel(BitTorrent::Session::instance()->bannedIPs(), this))
{
    m_ui->setupUi(this);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &BanListOptionsDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_sortFilter = new QSortFilterProxyModel(this);
    m_sortFilter->setDynamicSortFilter(true);
    m_sortFilter->setSourceModel(m_model);

    m_ui->bannedIPList->setModel(m_sortFilter);
    m_ui->bannedIPList->sortByColumn(0, Qt::AscendingOrder);
    m_ui->addressError->setField(m_ui->txtIP);

    auto *delegate = new RemovableRowDelegate(m_ui->bannedIPList);
    connect(delegate, &RemovableRowDelegate::removeRequested, this, &BanListOptionsDialog::removeAddresses);
    m_ui->bannedIPList->setItemDelegate(delegate);

    m_frame = new DialogFrame(this);

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        m_frame->resize(dialogSize);
}

BanListOptionsDialog::~BanListOptionsDialog()
{
    m_storeDialogSize = m_frame->size();
    delete m_ui;
}

void BanListOptionsDialog::accept()
{
    // An address that is written but not added yet must not get lost
    if (!m_ui->txtIP->text().trimmed().isEmpty())
    {
        on_buttonBanIP_clicked();
        if (!m_ui->txtIP->text().isEmpty())
            return;
    }

    if (m_modified)
    {
        // save to session
        QStringList IPList;
        // Operate on the m_sortFilter to grab the strings in sorted order
        for (int i = 0; i < m_sortFilter->rowCount(); ++i)
        {
            QModelIndex index = m_sortFilter->index(i, 0);
            IPList << index.data().toString();
        }
        BitTorrent::Session::instance()->setBannedIPs(IPList);
        QDialog::accept();
    }
    else
    {
        QDialog::reject();
    }
}

void BanListOptionsDialog::on_buttonBanIP_clicked()
{
    QString ip = m_ui->txtIP->text().trimmed();
    if (!Utils::Net::parseIPRange(ip, true))
    {
        m_ui->addressError->setText(tr("The entered IP address or range is invalid."));
        m_ui->txtIP->setFocus();
        return;
    }
    // the same IPv6 addresses could be written in different forms;
    // QHostAddress::toString() result format follows RFC5952;
    // thus we avoid duplicate entries pointing to the same address
    if (Utils::Net::isValidIP(ip))
        ip = QHostAddress(ip).toString();
    for (int i = 0; i < m_sortFilter->rowCount(); ++i)
    {
        QModelIndex index = m_sortFilter->index(i, 0);
        if (ip == index.data().toString())
        {
            m_ui->addressError->setText(tr("The entered IP is already banned."));
            m_ui->txtIP->setFocus();
            return;
        }
    }

    m_model->insertRow(m_model->rowCount());
    m_model->setData(m_model->index(m_model->rowCount() - 1, 0), ip);
    m_ui->txtIP->clear();
    m_modified = true;
}

void BanListOptionsDialog::keyPressEvent(QKeyEvent *event)
{
    // Enter adds the written address, so several can be added one after another
    if (((event->key() == Qt::Key_Return) || (event->key() == Qt::Key_Enter))
            && m_ui->txtIP->hasFocus() && !m_ui->txtIP->text().trimmed().isEmpty())
    {
        on_buttonBanIP_clicked();
        return;
    }

    QDialog::keyPressEvent(event);
}

void BanListOptionsDialog::removeAddresses(const QModelIndexList &rows)
{
    // Row numbers change with every row that is removed
    QList<QPersistentModelIndex> persistentRows;
    persistentRows.reserve(rows.size());
    for (const QModelIndex &row : rows)
        persistentRows.emplaceBack(row);
    for (const QPersistentModelIndex &row : asConst(persistentRows))
        m_sortFilter->removeRow(row.row());

    m_modified = true;
}

void BanListOptionsDialog::on_txtIP_textChanged(const QString &text)
{
    m_ui->addressError->setText({});
    m_ui->buttonBanIP->setEnabled(!text.trimmed().isEmpty());
}
