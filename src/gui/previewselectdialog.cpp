/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2011  Christophe Dumez <chris@qbittorrent.org>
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

#include "previewselectdialog.h"

#include <algorithm>

#include <QButtonGroup>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QRadioButton>

#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/path.h"
#include "base/utils/compare.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "design/dialogframe.h"
#include "ui_previewselectdialog.h"

#define SETTINGS_KEY(name) u"PreviewSelectDialog/" name

PreviewSelectDialog::PreviewSelectDialog(QWidget *parent, const BitTorrent::Torrent *torrent)
    : QDialog(parent)
    , m_ui {new Ui::PreviewSelectDialog}
    , m_files {new QButtonGroup(this)}
    , m_storeDialogSize {SETTINGS_KEY(u"FrameSize"_s)}
{
    m_ui->setupUi(this);

    m_ui->label->setText(tr("The following files from torrent \"%1\" support previewing, please select one of them:")
        .arg(torrent->name()));

    m_ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Preview"));
    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &PreviewSelectDialog::previewButtonClicked);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QList<int> fileIndexes;
    for (int i = 0; i < torrent->filesCount(); ++i)
    {
        if (Utils::Misc::isPreviewable(torrent->filePath(i)))
            fileIndexes.append(i);
    }
    const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> isLess;
    std::sort(fileIndexes.begin(), fileIndexes.end(), [torrent, &isLess](const int left, const int right)
    {
        return isLess(torrent->filePath(left).filename(), torrent->filePath(right).filename());
    });

    const QList<qreal> filesProgress = torrent->filesProgress();
    for (const int fileIndex : asConst(fileIndexes))
    {
        const QString name = torrent->filePath(fileIndex).filename();
        // The ampersand would underline a letter
        auto *button = new QRadioButton(QString(name).replace(u'&', u"&&"_s));
        button->setToolTip(name);
        button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        m_files->addButton(button, fileIndex);

        const qreal progress = filesProgress.value(fileIndex) * 100;
        const QString percent = (progress >= 100) ? u"100%"_s : (Utils::String::fromDouble(progress, 0) + u'%');
        auto *details = new QLabel(Utils::Misc::friendlyUnit(torrent->fileSize(fileIndex)) + u", " + percent);
        details->setForegroundRole(QPalette::PlaceholderText);

        auto *row = new QHBoxLayout;
        row->setSpacing(12);
        row->addWidget(button, 1);
        row->addWidget(details);
        m_ui->filesLayout->insertLayout((m_ui->filesLayout->count() - 1), row);
    }
    if (!fileIndexes.isEmpty())
        m_files->button(fileIndexes.first())->setChecked(true);

    m_ui->scrollArea->viewport()->setAutoFillBackground(false);
    m_ui->scrollAreaWidgetContents->setAutoFillBackground(false);

    m_frame = new DialogFrame(this);
    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        m_frame->resize(dialogSize);
}

PreviewSelectDialog::~PreviewSelectDialog()
{
    m_storeDialogSize = m_frame->size();
    delete m_ui;
}

void PreviewSelectDialog::previewButtonClicked()
{
    if (const int fileIndex = m_files->checkedId(); fileIndex >= 0)
        emit fileSelected(fileIndex);
}
