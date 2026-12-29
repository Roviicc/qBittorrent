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

#include "setlocationdialog.h"

#include <QPushButton>

#include "design/dialogframe.h"
#include "ui_setlocationdialog.h"

SetLocationDialog::SetLocationDialog(const Path &currentLocation, const QString &subtitle, QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::SetLocationDialog}
{
    m_ui->setupUi(this);

    m_ui->savePath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->savePath->setDialogCaption(tr("Choose save path"));
    m_ui->savePath->setSelectedPath(currentLocation);
    m_ui->savePath->setErrorLabel(m_ui->savePathError);
    m_ui->noteLabel->setTextFormat(Qt::PlainText);
    m_ui->noteLabel->setText(tr("The files will be moved here. Now in %1.").arg(currentLocation.toString()));

    m_ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Set location"));
    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &SetLocationDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_ui->savePath, &FileSystemPathEdit::selectedPathChanged, this, &SetLocationDialog::updateOkButton);

    auto *frame = new DialogFrame(this);
    frame->setSubtitle(subtitle);
    m_ui->savePath->setFocus();
    updateOkButton();
}

SetLocationDialog::~SetLocationDialog()
{
    delete m_ui;
}

Path SetLocationDialog::location() const
{
    return m_ui->savePath->selectedPath();
}

void SetLocationDialog::accept()
{
    if (const Path path = location(); !path.isValid() || !path.isAbsolute())
    {
        m_ui->savePathError->setText(tr("This is not a valid folder path."));
        m_ui->savePath->setFocus();
        return;
    }

    QDialog::accept();
}

void SetLocationDialog::updateOkButton()
{
    m_ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(!location().isEmpty() && !m_ui->savePathError->isActive());
}
