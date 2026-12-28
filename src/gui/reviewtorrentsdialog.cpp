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

#include "reviewtorrentsdialog.h"

#include <algorithm>

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrentinfo.h"
#include "base/global.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/utils/compare.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "addnewtorrentdialog.h"
#include "design/designicons.h"
#include "design/designtokens.h"
#include "design/dialogframe.h"
#include "design/feedback.h"
#include "torrenttagsdialog.h"
#include "ui_reviewtorrentsdialog.h"

ReviewTorrentsDialog::ReviewTorrentsDialog(const BitTorrent::AddTorrentParams &params, QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::ReviewTorrentsDialog}
    , m_params {params}
{
    m_ui->setupUi(this);
    m_ui->scrollArea->viewport()->setAutoFillBackground(false);
    m_ui->torrentsWidget->setAutoFillBackground(false);

    m_frame = new DialogFrame(this);
    m_frame->addFooterWidget(m_ui->checkBoxNeverShow);
    m_spaceBanner = new Banner(Banner::Type::Warning, this);
    m_spaceBanner->hide();
    m_frame->insertBanner(m_spaceBanner);

    const auto *session = BitTorrent::Session::instance();

    m_ui->savePath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->savePath->setDialogCaption(tr("Choose save path"));
    for (const Path &path : asConst(AddNewTorrentDialog::savePathHistory()))
        m_ui->savePath->addItem(path);
    m_ui->savePath->setSelectedPath(m_params.savePath.isEmpty() ? AddNewTorrentDialog::defaultSavePath() : m_params.savePath);
    m_ui->savePath->setErrorLabel(m_ui->savePathError);
    connect(m_ui->savePath, &FileSystemPathEdit::selectedPathChanged, this, &ReviewTorrentsDialog::updateSummary);

    QStringList categories = session->categories();
    std::ranges::sort(categories, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());
    m_ui->categoryComboBox->addItem(QString());
    m_ui->categoryComboBox->addItems(categories);
    m_ui->categoryComboBox->setCurrentText(m_params.category.isEmpty() ? AddNewTorrentDialog::defaultCategory() : m_params.category);
    m_ui->categoryError->setField(m_ui->categoryComboBox);
    connect(m_ui->categoryComboBox, &QComboBox::currentTextChanged, this, [this](const QString &name)
    {
        const bool isValid = name.isEmpty() || BitTorrent::Session::isValidCategoryName(name);
        m_ui->categoryError->setText(isValid ? QString() : tr("Invalid category name"));
        updateSavePath();
        updateSummary();
    });

    m_ui->tagsLineEdit->setText(Utils::String::joinIntoString(m_params.tags, u", "_s));
    m_ui->tagsEditButton->setIcon(Design::icon(u"more"_s, Design::Token::TextPrimary));
    connect(m_ui->tagsEditButton, &QAbstractButton::clicked, this, [this]
    {
        auto *dialog = new TorrentTagsDialog(m_params.tags, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::accepted, this, [this, dialog]
        {
            m_params.tags = dialog->tags();
            m_ui->tagsLineEdit->setText(Utils::String::joinIntoString(m_params.tags, u", "_s));
        });
        dialog->open();
    });

    m_ui->startTorrentCheckBox->setChecked(!m_params.addStopped.value_or(session->isAddTorrentStopped()));
    m_ui->addToQueueTopCheckBox->setChecked(m_params.addToQueueTop.value_or(session->isAddTorrentToQueueTop()));

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &ReviewTorrentsDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &ReviewTorrentsDialog::reject);

    updateSavePath();
    updateSummary();
}

ReviewTorrentsDialog::~ReviewTorrentsDialog()
{
    delete m_ui;
}

void ReviewTorrentsDialog::addTorrent(const QString &source, const BitTorrent::TorrentDescriptor &torrentDescr)
{
    Entry &entry = createEntry(source);
    entry.torrentDescr = torrentDescr;
    if (!torrentDescr.info())
        BitTorrent::Session::instance()->downloadMetadata(torrentDescr);

    updateEntry(entry);
    updateSummary();
}

void ReviewTorrentsDialog::addExistingTorrent(const QString &source, const QString &name)
{
    Entry &entry = createEntry(source);
    setName(entry, name);
    setUnavailable(entry, tr("Torrent is already present"), false);
    updateSummary();
}

void ReviewTorrentsDialog::addLink(const QString &url)
{
    updateEntry(createEntry(url));
    updateSummary();

    const auto *pref = Preferences::instance();
    Net::DownloadManager::instance()->download(Net::DownloadRequest(url).limit(pref->getTorrentFileSizeLimit())
            , pref->useProxyForGeneralPurposes(), this, &ReviewTorrentsDialog::onDownloadFinished);
}

void ReviewTorrentsDialog::updateMetadata(const BitTorrent::TorrentInfo &metadata)
{
    for (Entry &entry : m_entries)
    {
        if (!entry.torrentDescr || entry.torrentDescr->info() || !metadata.matchesInfoHash(entry.torrentDescr->infoHash()))
            continue;

        entry.torrentDescr->setTorrentInfo(metadata);
        updateEntry(entry);
        updateSummary();
    }
}

bool ReviewTorrentsDialog::contains(const BitTorrent::InfoHash &infoHash) const
{
    return std::ranges::any_of(m_entries, [&infoHash](const Entry &entry)
    {
        return entry.torrentDescr && (entry.torrentDescr->infoHash() == infoHash);
    });
}

void ReviewTorrentsDialog::accept()
{
    const Path savePath = m_ui->savePath->selectedPath();
    if (!isAutoTMM() && (!savePath.isValid() || savePath.isEmpty()))
    {
        m_ui->savePathError->setText(tr("The \"Save at\" path contains invalid characters."));
        m_ui->savePath->setFocus();
        return;
    }

    if (!isAutoTMM())
        AddNewTorrentDialog::addToSavePathHistory(savePath);

    const BitTorrent::AddTorrentParams params = commonParams();
    for (const Entry &entry : asConst(m_entries))
    {
        if (!entry.checkBox->isChecked() || entry.isUnavailable)
        {
            cancelMetadata(entry);
            emit torrentRejected(entry.source);
        }
        else if (entry.torrentDescr)
        {
            emit torrentAccepted(entry.source, *entry.torrentDescr, entry.params.value_or(params));
        }
        else
        {
            emit linkAccepted(entry.source, params);
        }
    }

    if (m_ui->checkBoxNeverShow->isChecked())
        Preferences::instance()->setAddNewTorrentDialogEnabled(false);

    QDialog::accept();
}

void ReviewTorrentsDialog::reject()
{
    for (const Entry &entry : asConst(m_entries))
    {
        cancelMetadata(entry);
        emit torrentRejected(entry.source);
    }

    QDialog::reject();
}

void ReviewTorrentsDialog::onDownloadFinished(const Net::DownloadResult &result)
{
    const auto iter = std::ranges::find_if(m_entries, [&result](const Entry &entry)
    {
        return (entry.source == result.url) && !entry.torrentDescr && !entry.isUnavailable;
    });
    if (iter == m_entries.end())
        return;

    Entry &entry = *iter;
    const auto process = [this, &entry](const nonstd::expected<BitTorrent::TorrentDescriptor, QString> &descriptor)
    {
        if (!descriptor)
        {
            setUnavailable(entry, descriptor.error(), true);
            return;
        }

        const BitTorrent::InfoHash infoHash = descriptor.value().infoHash();
        if (contains(infoHash) || BitTorrent::Session::instance()->findTorrent(infoHash))
        {
            setUnavailable(entry, tr("Torrent is already present"), false);
            return;
        }

        entry.torrentDescr = descriptor.value();
        if (!entry.torrentDescr->info())
            BitTorrent::Session::instance()->downloadMetadata(*entry.torrentDescr);
        updateEntry(entry);
    };

    switch (result.status)
    {
    case Net::DownloadStatus::Success:
        process(BitTorrent::TorrentDescriptor::load(result.data));
        break;
    case Net::DownloadStatus::RedirectedToMagnet:
        process(BitTorrent::TorrentDescriptor::parse(result.magnetURI));
        break;
    default:
        setUnavailable(entry, result.errorString, true);
    }
    updateSummary();
}

ReviewTorrentsDialog::Entry &ReviewTorrentsDialog::createEntry(const QString &source)
{
    Entry entry;
    entry.source = source;
    entry.row = new QWidget;
    entry.checkBox = new QCheckBox;
    entry.checkBox->setChecked(true);
    entry.checkBox->setFont(Design::font(Design::TextStyle::BodyMedium));
    connect(entry.checkBox, &QCheckBox::toggled, this, &ReviewTorrentsDialog::updateSummary);
    entry.infoLabel = new QLabel;
    entry.infoLabel->setProperty("textStyle", u"caption"_s);
    entry.infoLabel->setTextFormat(Qt::PlainText);
    entry.infoLabel->setWordWrap(true);
    entry.infoLabel->setIndent(24);
    entry.openButton = new QToolButton;
    entry.openButton->setAutoRaise(true);
    entry.openButton->setIcon(Design::icon((isRightToLeft() ? u"chevron-left"_s : u"chevron-right"_s), Design::Token::TextPrimary));
    entry.openButton->setToolTip(tr("Torrent options"));
    connect(entry.openButton, &QAbstractButton::clicked, this, [this, index = m_entries.size()] { openEntry(index); });

    auto *textLayout = new QVBoxLayout;
    textLayout->setSpacing(2);
    textLayout->addWidget(entry.checkBox);
    textLayout->addWidget(entry.infoLabel);
    auto *rowLayout = new QHBoxLayout;
    rowLayout->setContentsMargins(0, 8, 0, 8);
    rowLayout->setSpacing(8);
    rowLayout->addLayout(textLayout, 1);
    rowLayout->addWidget(entry.openButton);
    auto *line = new QWidget;
    line->setFixedHeight(1);
    line->setAutoFillBackground(true);
    line->setBackgroundRole(QPalette::Mid);
    auto *layout = new QVBoxLayout(entry.row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(rowLayout);
    layout->addWidget(line);

    // The last item is the stretch
    m_ui->torrentsLayout->insertWidget((m_ui->torrentsLayout->count() - 1), entry.row);
    m_entries.append(entry);
    return m_entries.last();
}

void ReviewTorrentsDialog::setName(Entry &entry, const QString &name) const
{
    // The full name is in the tooltip
    const int width = 380;
    entry.checkBox->setText(entry.checkBox->fontMetrics().elidedText(name, Qt::ElideMiddle, width).replace(u'&', u"&&"_s));
    entry.checkBox->setToolTip(name);
}

void ReviewTorrentsDialog::updateEntry(Entry &entry)
{
    if (!entry.torrentDescr)
    {
        setName(entry, entry.source);
        entry.infoLabel->setText(tr("Downloading torrent..."));
        entry.openButton->setEnabled(false);
        return;
    }

    const std::optional<BitTorrent::TorrentInfo> &info = entry.torrentDescr->info();
    const QString descrName = entry.torrentDescr->name();
    const QString name = descrName.isEmpty() ? tr("Magnet link") : descrName;
    setName(entry, name);
    entry.openButton->setEnabled(info.has_value());
    entry.openButton->setAccessibleName(tr("Torrent options") + u", " + name);

    if (!info)
    {
        entry.infoLabel->setText(tr("Retrieving metadata..."));
        return;
    }

    const QString size = Utils::Misc::friendlyUnit(info->totalSize());
    const QString text = (info->filesCount() == 1)
            ? tr("%1, 1 file", "Example: 412 MiB, 1 file").arg(size)
            : tr("%1, %2 files", "Example: 412 MiB, 9 files").arg(size, QString::number(info->filesCount()));
    entry.infoLabel->setText(entry.params ? tr("%1, own options", "Example: 412 MiB, 9 files, own options").arg(text) : text);
}

void ReviewTorrentsDialog::setUnavailable(Entry &entry, const QString &reason, const bool isError)
{
    entry.isUnavailable = true;
    entry.checkBox->setChecked(false);
    entry.checkBox->setEnabled(false);
    entry.openButton->setEnabled(false);
    entry.infoLabel->setText(reason);
    if (!isError)
        return;

    QPalette palette = entry.infoLabel->palette();
    palette.setColor(QPalette::WindowText, Design::color(Design::Token::StatusError));
    entry.infoLabel->setPalette(palette);
    entry.infoLabel->setForegroundRole(QPalette::WindowText);
}

void ReviewTorrentsDialog::openEntry(const qsizetype index)
{
    const Entry &entry = m_entries.at(index);
    auto *dialog = new AddNewTorrentDialog(*entry.torrentDescr, entry.params.value_or(commonParams()), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setReviewMode();
    connect(dialog, &AddNewTorrentDialog::torrentAccepted, this
            , [this, index](const BitTorrent::TorrentDescriptor &torrentDescr, const BitTorrent::AddTorrentParams &params)
    {
        Entry &entry = m_entries[index];
        entry.torrentDescr = torrentDescr;
        entry.params = params;
        updateEntry(entry);
        updateSummary();
    });
    dialog->open();
}

void ReviewTorrentsDialog::cancelMetadata(const Entry &entry) const
{
    if (entry.torrentDescr && !entry.torrentDescr->info())
        BitTorrent::Session::instance()->cancelDownloadMetadata(entry.torrentDescr->infoHash().toTorrentID());
}

bool ReviewTorrentsDialog::isAutoTMM() const
{
    return m_params.useAutoTMM.value_or(!BitTorrent::Session::instance()->isAutoTMMDisabledByDefault());
}

void ReviewTorrentsDialog::updateSavePath()
{
    // The category decides where the files go
    if (!isAutoTMM())
        return;

    m_ui->savePath->setEnabled(false);
    m_ui->savePath->setSelectedPath(BitTorrent::Session::instance()->categorySavePath(m_ui->categoryComboBox->currentText()));
}

void ReviewTorrentsDialog::updateSummary()
{
    int count = 0;
    qint64 size = 0;
    for (const Entry &entry : asConst(m_entries))
    {
        if (!entry.checkBox->isChecked())
            continue;

        ++count;
        if (entry.torrentDescr && entry.torrentDescr->info())
            size += entry.torrentDescr->info()->totalSize();
    }

    const QString title = (count == 1) ? tr("Add torrent") : tr("Add %1 torrents").arg(count);
    setWindowTitle(title);
    QPushButton *addButton = m_ui->buttonBox->button(QDialogButtonBox::Ok);
    addButton->setText(title);
    addButton->setEnabled((count > 0) && !m_ui->categoryError->isActive() && (isAutoTMM() || !m_ui->savePathError->isActive()));

    const qint64 freeBytes = Utils::Fs::freeDiskSpaceOnPath(m_ui->savePath->selectedPath());
    const QString freeSpace = Utils::Misc::friendlyUnit(freeBytes);
    m_frame->setSubtitle(tr("%1 (Free space on disk: %2)")
            .arg(((size > 0) ? Utils::Misc::friendlyUnit(size) : tr("Not available", "This size is unavailable.")), freeSpace));

    const bool isSpaceLow = (freeBytes >= 0) && (size > freeBytes);
    if (isSpaceLow)
        m_spaceBanner->setText(tr("The selected files need %1. This disk has %2 free.").arg(Utils::Misc::friendlyUnit(size), freeSpace));
    m_spaceBanner->setVisible(isSpaceLow);
}

BitTorrent::AddTorrentParams ReviewTorrentsDialog::commonParams() const
{
    BitTorrent::AddTorrentParams params = m_params;
    params.category = m_ui->categoryComboBox->currentText();
    params.addStopped = !m_ui->startTorrentCheckBox->isChecked();
    params.addToQueueTop = m_ui->addToQueueTopCheckBox->isChecked();
    params.useAutoTMM = isAutoTMM();
    if (!isAutoTMM())
        params.savePath = m_ui->savePath->selectedPath();
    return params;
}
