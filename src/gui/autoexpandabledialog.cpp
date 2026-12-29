/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2013  Nick Tiskov <daymansmail@gmail.com>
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

#include "autoexpandabledialog.h"

#include "base/path.h"
#include "design/dialogframe.h"
#include "ui_autoexpandabledialog.h"

AutoExpandableDialog::AutoExpandableDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::AutoExpandableDialog)
{
    m_ui->setupUi(this);

    m_ui->textError->setField(m_ui->textEdit);
    connect(m_ui->textEdit, &QLineEdit::textChanged, this, [this] { m_ui->textError->setText({}); });
    new DialogFrame(this);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

AutoExpandableDialog::~AutoExpandableDialog()
{
    delete m_ui;
}

QString AutoExpandableDialog::getText(QWidget *parent, const QString &title, const QString &label,
                                      QLineEdit::EchoMode mode, const QString &text,
                                      bool *ok, const bool excludeExtension, Qt::InputMethodHints inputMethodHints)
{
    AutoExpandableDialog d(parent);
    d.setWindowTitle(title);
    d.m_ui->textLabel->setText(label);
    d.m_ui->textEdit->setText(text);
    d.m_ui->textEdit->setEchoMode(mode);
    d.m_ui->textEdit->setInputMethodHints(inputMethodHints);

    d.m_ui->textEdit->selectAll();
    if (excludeExtension)
    {
        const QString extension = Path(text).extension();
        if (!extension.isEmpty())
            d.m_ui->textEdit->setSelection(0, (text.length() - extension.length()));
    }

    bool res = d.exec();
    if (ok)
        *ok = res;

    if (!res) return {};

    return d.m_ui->textEdit->text();
}

std::optional<QString> AutoExpandableDialog::getValidText(QWidget *parent, const QString &title, const QString &label
        , const QString &text, const Validator &validator, const Qt::InputMethodHints inputMethodHints, const QLineEdit::EchoMode mode)
{
    AutoExpandableDialog dialog {parent};
    dialog.setWindowTitle(title);
    dialog.m_ui->textLabel->setText(label);
    dialog.m_ui->textEdit->setEchoMode(mode);
    dialog.m_ui->textEdit->setInputMethodHints(inputMethodHints);
    dialog.m_ui->textEdit->setText(text);
    dialog.m_ui->textEdit->selectAll();
    dialog.m_validator = validator;

    if (dialog.exec() != QDialog::Accepted)
        return std::nullopt;
    return dialog.m_ui->textEdit->text();
}

void AutoExpandableDialog::accept()
{
    if (m_validator)
    {
        if (const QString error = m_validator(m_ui->textEdit->text()); !error.isEmpty())
        {
            m_ui->textError->setText(error);
            m_ui->textEdit->setFocus();
            return;
        }
    }

    QDialog::accept();
}
