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

#pragma once

#include <optional>

#include <QDialog>
#include <QList>

#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/torrentdescriptor.h"

class QCheckBox;
class QLabel;
class QToolButton;

class Banner;
class DialogFrame;

namespace BitTorrent
{
    class TorrentInfo;
}

namespace Net
{
    struct DownloadResult;
}

namespace Ui
{
    class ReviewTorrentsDialog;
}

// Adds several torrents with one set of options. Each torrent can also be opened to choose its own options.
class ReviewTorrentsDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ReviewTorrentsDialog)

public:
    ReviewTorrentsDialog(const BitTorrent::AddTorrentParams &params, QWidget *parent);
    ~ReviewTorrentsDialog() override;

    void addTorrent(const QString &source, const BitTorrent::TorrentDescriptor &torrentDescr);
    // Only shows that the torrent cannot be added again
    void addExistingTorrent(const QString &source, const QString &name);
    // The torrent file is downloaded while the dialog is open
    void addLink(const QString &url);
    void updateMetadata(const BitTorrent::TorrentInfo &metadata);

    bool contains(const BitTorrent::InfoHash &infoHash) const;

    void reject() override;

signals:
    void torrentAccepted(const QString &source, const BitTorrent::TorrentDescriptor &torrentDescr, const BitTorrent::AddTorrentParams &params);
    // The torrent file is not downloaded yet
    void linkAccepted(const QString &url, const BitTorrent::AddTorrentParams &params);
    void torrentRejected(const QString &source);

private:
    struct Entry
    {
        QString source;
        std::optional<BitTorrent::TorrentDescriptor> torrentDescr;
        // Only set if the torrent has its own options
        std::optional<BitTorrent::AddTorrentParams> params;
        // The torrent cannot be added
        bool isUnavailable = false;

        QWidget *row = nullptr;
        QCheckBox *checkBox = nullptr;
        QLabel *infoLabel = nullptr;
        QToolButton *openButton = nullptr;
    };

    void accept() override;

    void onDownloadFinished(const Net::DownloadResult &result);
    Entry &createEntry(const QString &source);
    void setName(Entry &entry, const QString &name) const;
    void updateEntry(Entry &entry);
    void setUnavailable(Entry &entry, const QString &reason, bool isError);
    void openEntry(qsizetype index);
    void cancelMetadata(const Entry &entry) const;
    bool isAutoTMM() const;
    void updateSavePath();
    void updateSummary();
    BitTorrent::AddTorrentParams commonParams() const;

    Ui::ReviewTorrentsDialog *m_ui = nullptr;
    DialogFrame *m_frame = nullptr;
    Banner *m_spaceBanner = nullptr;
    BitTorrent::AddTorrentParams m_params;
    QList<Entry> m_entries;
};
