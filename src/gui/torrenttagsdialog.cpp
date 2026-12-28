/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2024  Vladimir Golovnev <glassez@yandex.ru>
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

#include "torrenttagsdialog.h"

#include <QCheckBox>
#include <QSet>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "utils.h"

#include "design/dialogframe.h"
#include "ui_torrenttagsdialog.h"

#define SETTINGS_KEY(name) u"GUI/TorrentTagsDialog/" name

TorrentTagsDialog::TorrentTagsDialog(const TagSet &initialTags, QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::TorrentTagsDialog}
    , m_storeDialogSize {SETTINGS_KEY(u"FrameSize"_s)}
{
    m_ui->setupUi(this);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_ui->scrollArea->viewport()->setAutoFillBackground(false);
    m_ui->scrollAreaWidgetContents->setAutoFillBackground(false);
    for (const Tag &tag : asConst(initialTags.united(BitTorrent::Session::instance()->tags())))
        addTagWidget(tag, initialTags.contains(tag));

    m_ui->tagError->setField(m_ui->lineEditTag);
    connect(m_ui->lineEditTag, &QLineEdit::textChanged, this, [this](const QString &text)
    {
        m_ui->tagError->setText({});
        m_ui->buttonAdd->setEnabled(!text.trimmed().isEmpty());
    });
    connect(m_ui->buttonAdd, &QAbstractButton::clicked, this, &TorrentTagsDialog::addNewTag);

    m_frame = new DialogFrame(this);
    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        m_frame->resize(dialogSize);
}

TorrentTagsDialog::~TorrentTagsDialog()
{
    m_storeDialogSize = m_frame->size();
    delete m_ui;
}

TagSet TorrentTagsDialog::tags() const
{
    TagSet tags;
    for (const auto &[tag, checkBox] : m_tagWidgets)
    {
        if (checkBox->isChecked())
            tags.insert(tag);
    }

    return tags;
}

void TorrentTagsDialog::accept()
{
    // Enter adds the written tag first
    if (!m_ui->lineEditTag->text().trimmed().isEmpty() && !addNewTag())
        return;

    QDialog::accept();
}

void TorrentTagsDialog::addTagWidget(const Tag &tag, const bool isChecked)
{
    auto *checkBox = new QCheckBox(Utils::Gui::tagToWidgetText(tag));
    checkBox->setChecked(isChecked);
    m_ui->tagsLayout->insertWidget((m_ui->tagsLayout->count() - 1), checkBox);
    m_tagWidgets.emplaceBack(tag, checkBox);
}

bool TorrentTagsDialog::addNewTag()
{
    const Tag tag {m_ui->lineEditTag->text().trimmed()};
    if (!tag.isValid())
    {
        m_ui->tagError->setText(tr("Tag name '%1' is invalid.").arg(tag.toString()));
        m_ui->lineEditTag->setFocus();
        return false;
    }

    for (const auto &[existingTag, checkBox] : asConst(m_tagWidgets))
    {
        if (existingTag == tag)
        {
            m_ui->tagError->setText(tr("Tag name already exists."));
            m_ui->lineEditTag->setFocus();
            return false;
        }
    }

    addTagWidget(tag, true);
    m_ui->lineEditTag->clear();
    m_ui->lineEditTag->setFocus();
    return true;
}
