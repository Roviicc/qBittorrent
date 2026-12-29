/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015-2026  Vladimir Golovnev <glassez@yandex.ru>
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

#include "guiaddtorrentmanager.h"

#include <QPointer>
#include <QScreen>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/torrentfileguard.h"
#include "addnewtorrentdialog.h"
#include "design/feedback.h"
#include "interfaces/iguiapplication.h"
#include "mainwindow.h"
#include "reviewtorrentsdialog.h"
#include "transferlistwidget.h"

namespace
{
    void adjustDialogGeometry(QWidget *dialog, const QWidget *parentWindow)
    {
        // It is preferable to place the dialog in the center of the parent window.
        // However, if it goes beyond the current screen, then move it so that it fits there
        // (or, if the dialog is larger than the current screen, at least make sure that
        // the upper/left coordinates of the dialog are inside it).

        const QRect screenGeometry = parentWindow->screen()->availableGeometry();
        const QRect parentGeometry = (parentWindow->isMaximized() || parentWindow->isFullScreen())
                ? screenGeometry : parentWindow->geometry();

        QRect dialogGeometry = dialog->geometry();
        dialogGeometry.moveCenter(parentGeometry.center());

        QPoint delta = screenGeometry.bottomRight() - dialogGeometry.bottomRight();
        if (delta.x() > 0)
            delta.setX(0);
        if (delta.y() > 0)
            delta.setY(0);
        dialogGeometry.translate(delta);

        const QPoint frameOffset {10, 40};
        delta = screenGeometry.topLeft() - dialogGeometry.topLeft() + frameOffset;
        if (delta.x() < 0)
            delta.setX(0);
        if (delta.y() < 0)
            delta.setY(0);
        dialogGeometry.translate(delta);

        dialog->setGeometry(dialogGeometry);
    }
}

GUIAddTorrentManager::GUIAddTorrentManager(IGUIApplication *app, BitTorrent::Session *session, QObject *parent)
    : GUIApplicationComponent(app, session, parent)
{
    connect(btSession(), &BitTorrent::Session::metadataDownloaded, this, &GUIAddTorrentManager::onMetadataDownloaded);
    connect(this, &AddTorrentManager::duplicateTorrentDetected, this
            , [this](const QString &source, BitTorrent::Torrent *torrent)
    {
        // A link is downloaded first, so its result comes later
        const bool isAddedByUser = m_sourcesAddedByUser.remove(source) || m_isAddedByUser;
        if (!isAddedByUser || !torrent)
            return;

        const Toast *toast = Toast::show(this->app()->mainWindow(), Toast::Type::Info
                , tr("“%1” is already in the transfer list.").arg(torrent->name()), tr("Show in list"));
        connect(toast, &Toast::actionTriggered, this, [this, torrent = QPointer<BitTorrent::Torrent>(torrent)]
        {
            if (torrent)
                this->app()->mainWindow()->showTorrent(torrent);
        });
    });
    connect(this, &AddTorrentManager::torrentAdded, this, [this](const QString &source, BitTorrent::Torrent *torrent)
    {
        // The transfer list shows it itself
        MainWindow *mainWindow = this->app()->mainWindow();
        if (!m_sourcesAddedByUser.remove(source) || mainWindow->isTransferListShown())
            return;

        const Toast *toast = Toast::show(mainWindow, Toast::Type::Success, tr("Added “%1”.").arg(torrent->name()), tr("Show in list"));
        connect(toast, &Toast::actionTriggered, this, [this, torrent = QPointer<BitTorrent::Torrent>(torrent)]
        {
            if (torrent)
                this->app()->mainWindow()->showTorrent(torrent);
        });
    });
    connect(this, &AddTorrentManager::addTorrentFailed, this, [this](const QString &source) { m_sourcesAddedByUser.remove(source); });
}

GUIAddTorrentManager::~GUIAddTorrentManager()
{
    for (AddNewTorrentDialog *dialog : asConst(m_dialogs))
    {
        dialog->disconnect(this);
        dialog->reject();
        // `dialog` should be deleted here in order to avoid accessing
        // already deleted core components when deleting later
        delete dialog;
    }

    if (m_reviewDialog)
    {
        m_reviewDialog->disconnect(this);
        m_reviewDialog->reject();
        delete m_reviewDialog;
    }
}

bool GUIAddTorrentManager::addTorrent(const QString &source, const BitTorrent::AddTorrentParams &params, const AddTorrentOption option)
{
    // `source`: .torrent file path,  magnet URI or URL

    if (source.isEmpty())
        return false;

    // A torrent that was removed a moment ago can be added again
    app()->mainWindow()->transferListWidget()->finishRemoval();

    const auto *pref = Preferences::instance();

    if ((option == AddTorrentOption::SkipDialog)
            || ((option == AddTorrentOption::Default) && !pref->isAddNewTorrentDialogEnabled()))
    {
        // The dialog would tell it
        m_isAddedByUser = (option == AddTorrentOption::Default);
        const bool isAdded = AddTorrentManager::addTorrent(source, params);
        m_isAddedByUser = false;
        if (isAdded)
            m_sourcesAddedByUser.insert(source);
        return isAdded;
    }

    if (Net::DownloadManager::hasSupportedScheme(source))
    {
        if (m_downloadedTorrents.contains(source))
            return true;

        LogMsg(tr("Downloading torrent... Source: \"%1\"").arg(source));
        // Launch downloader
        Net::DownloadManager::instance()->download(Net::DownloadRequest(source).limit(pref->getTorrentFileSizeLimit())
                , pref->useProxyForGeneralPurposes(), this, &GUIAddTorrentManager::onDownloadFinished);
        m_downloadedTorrents[source] = params;

        return true;
    }

    if (const auto parseResult = BitTorrent::TorrentDescriptor::parse(source))
    {
        return processTorrent(source, parseResult.value(), params);
    }
    else if (source.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        handleAddTorrentFailed(source, parseResult.error());
        return false;
    }

    const Path decodedPath {source.startsWith(u"file://", Qt::CaseInsensitive)
            ? QUrl::fromEncoded(source.toLocal8Bit()).toLocalFile() : source};
    auto torrentFileGuard = std::make_shared<TorrentFileGuard>(decodedPath);
    if (const auto loadResult = BitTorrent::TorrentDescriptor::loadFromFile(decodedPath))
    {
        const BitTorrent::TorrentDescriptor &torrentDescriptor = loadResult.value();
        const bool isProcessing = processTorrent(source, torrentDescriptor, params);
        if (isProcessing)
            setTorrentFileGuard(source, torrentFileGuard);
        return isProcessing;
    }
    else
    {
        handleAddTorrentFailed(decodedPath.toString(), loadResult.error());
        return false;
    }

    return false;
}

void GUIAddTorrentManager::addTorrents(const QStringList &sources, const BitTorrent::AddTorrentParams &params, const AddTorrentOption option)
{
    const bool isDialogSkipped = (option == AddTorrentOption::SkipDialog)
            || ((option == AddTorrentOption::Default) && !Preferences::instance()->isAddNewTorrentDialogEnabled());
    if ((sources.size() < 2) || isDialogSkipped)
    {
        for (const QString &source : sources)
            addTorrent(source, params, option);
        return;
    }

    app()->mainWindow()->transferListWidget()->finishRemoval();

    struct ParsedTorrent
    {
        QString source;
        std::optional<BitTorrent::TorrentDescriptor> torrentDescr;
    };
    // Sources and names
    QList<std::pair<QString, QString>> existingTorrents;
    QList<ParsedTorrent> parsedTorrents;
    parsedTorrents.reserve(sources.size());
    QSet<BitTorrent::InfoHash> infoHashes;

    for (const QString &source : sources)
    {
        if (source.isEmpty())
            continue;

        if (Net::DownloadManager::hasSupportedScheme(source))
        {
            const bool isKnown = std::ranges::any_of(asConst(parsedTorrents), [&source](const ParsedTorrent &torrent) { return torrent.source == source; });
            if (!isKnown)
                parsedTorrents.append({source, std::nullopt});
            continue;
        }

        std::shared_ptr<TorrentFileGuard> torrentFileGuard;
        auto result = BitTorrent::TorrentDescriptor::parse(source);
        if (!result && !source.startsWith(u"magnet:", Qt::CaseInsensitive))
        {
            const Path path {source.startsWith(u"file://", Qt::CaseInsensitive)
                    ? QUrl::fromEncoded(source.toLocal8Bit()).toLocalFile() : source};
            torrentFileGuard = std::make_shared<TorrentFileGuard>(path);
            result = BitTorrent::TorrentDescriptor::loadFromFile(path);
        }
        if (!result)
        {
            handleAddTorrentFailed(source, result.error());
            continue;
        }

        const BitTorrent::TorrentDescriptor &torrentDescr = result.value();
        const BitTorrent::InfoHash infoHash = torrentDescr.infoHash();
        if (BitTorrent::Torrent *torrent = btSession()->findTorrent(infoHash))
        {
            handleDuplicateTorrent(source, torrentDescr, torrent);
            existingTorrents.append({source, torrent->name()});
            continue;
        }
        if (infoHashes.contains(infoHash) || m_dialogs.contains(infoHash) || (m_reviewDialog && m_reviewDialog->contains(infoHash)))
            continue;

        infoHashes.insert(infoHash);
        if (torrentFileGuard)
            setTorrentFileGuard(source, torrentFileGuard);
        parsedTorrents.append({source, torrentDescr});
    }

    if (parsedTorrents.isEmpty())
        return;

    if ((parsedTorrents.size() == 1) && existingTorrents.isEmpty() && !m_reviewDialog)
    {
        const ParsedTorrent &torrent = parsedTorrents.first();
        if (torrent.torrentDescr)
            processTorrent(torrent.source, *torrent.torrentDescr, params);
        else
            addTorrent(torrent.source, params, option);
        return;
    }

    ReviewTorrentsDialog *dialog = reviewDialog(params);
    for (const ParsedTorrent &torrent : asConst(parsedTorrents))
    {
        if (torrent.torrentDescr)
            dialog->addTorrent(torrent.source, *torrent.torrentDescr);
        else
            dialog->addLink(torrent.source);
    }
    for (const auto &[source, name] : asConst(existingTorrents))
        dialog->addExistingTorrent(source, name);
    dialog->show();
}

ReviewTorrentsDialog *GUIAddTorrentManager::reviewDialog(const BitTorrent::AddTorrentParams &params)
{
    if (m_reviewDialog)
        return m_reviewDialog;

#ifdef Q_OS_MACOS
    const bool attached = false;
#else
    const bool attached = Preferences::instance()->isAddNewTorrentDialogAttached();
#endif

    m_reviewDialog = new ReviewTorrentsDialog(params, (attached ? app()->mainWindow() : nullptr));
    m_reviewDialog->setAttribute(Qt::WA_DeleteOnClose);
    if (attached)
        m_reviewDialog->setWindowModality(Qt::WindowModal);
    else
        m_reviewDialog->setWindowFlags(Qt::Window);

    connect(m_reviewDialog, &ReviewTorrentsDialog::torrentAccepted, this
            , [this](const QString &source, const BitTorrent::TorrentDescriptor &torrentDescr, const BitTorrent::AddTorrentParams &torrentParams)
    {
        addTorrentToSession(source, torrentDescr, torrentParams);
    });
    connect(m_reviewDialog, &ReviewTorrentsDialog::linkAccepted, this
            , [this](const QString &url, const BitTorrent::AddTorrentParams &torrentParams)
    {
        AddTorrentManager::addTorrent(url, torrentParams);
    });
    connect(m_reviewDialog, &ReviewTorrentsDialog::torrentRejected, this, [this](const QString &source)
    {
        releaseTorrentFileGuard(source);
    });
    connect(m_reviewDialog, &QDialog::finished, this, [this] { m_reviewDialog.clear(); });

    return m_reviewDialog;
}

void GUIAddTorrentManager::showExistingTorrentDialog(const BitTorrent::TorrentDescriptor &torrentDescr, BitTorrent::Torrent *torrent)
{
    BitTorrent::TorrentDescriptor shownDescr = torrentDescr;
    if (!shownDescr.info() && torrent->hasMetadata())
        shownDescr.setTorrentInfo(torrent->info());

    // We cannot merge trackers for private torrent but we still notify user
    // about duplicate torrent if confirmation dialog is enabled.
    const bool isPrivate = torrent->isPrivate() || (shownDescr.info() && shownDescr.info()->isPrivate());

    BitTorrent::AddTorrentParams params;
    params.category = torrent->category();
    params.tags = torrent->tags();
    params.savePath = torrent->savePath();
    params.useAutoTMM = torrent->isAutoTMMEnabled();

    auto *dialog = new AddNewTorrentDialog(shownDescr, params, app()->mainWindow());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setExistingTorrent(torrent, !isPrivate);
    connect(dialog, &AddNewTorrentDialog::mergeAccepted, this, [torrentDescr, torrent = QPointer<BitTorrent::Torrent>(torrent)]
    {
        // The torrent may have been removed while the dialog was open
        if (torrent)
        {
            torrent->addTrackers(torrentDescr.trackers());
            torrent->addUrlSeeds(torrentDescr.urlSeeds());
        }
    });
    connect(dialog, &AddNewTorrentDialog::showInListRequested, this, [this, torrent = QPointer<BitTorrent::Torrent>(torrent)]
    {
        if (torrent)
            app()->mainWindow()->showTorrent(torrent);
    });
    dialog->show();
}

void GUIAddTorrentManager::onDownloadFinished(const Net::DownloadResult &result)
{
    const QString &source = result.url;
    const BitTorrent::AddTorrentParams addTorrentParams = m_downloadedTorrents.take(source);

    switch (result.status)
    {
    case Net::DownloadStatus::Success:
        if (const auto loadResult = BitTorrent::TorrentDescriptor::load(result.data))
            processTorrent(source, loadResult.value(), addTorrentParams);
        else
            handleAddTorrentFailed(source, loadResult.error());
        break;
    case Net::DownloadStatus::RedirectedToMagnet:
        if (const auto parseResult = BitTorrent::TorrentDescriptor::parse(result.magnetURI))
            processTorrent(source, parseResult.value(), addTorrentParams);
        else
            handleAddTorrentFailed(source, parseResult.error());
        break;
    default:
        handleAddTorrentFailed(source, result.errorString);
    }
}

void GUIAddTorrentManager::onMetadataDownloaded(const BitTorrent::TorrentInfo &metadata)
{
    Q_ASSERT(metadata.isValid());
    if (!metadata.isValid()) [[unlikely]]
        return;

    for (const auto &[infoHash, dialog] : asConst(m_dialogs).asKeyValueRange())
    {
        if (metadata.matchesInfoHash(infoHash))
            dialog->updateMetadata(metadata);
    }

    if (m_reviewDialog)
        m_reviewDialog->updateMetadata(metadata);
}

bool GUIAddTorrentManager::processTorrent(const QString &source
        , const BitTorrent::TorrentDescriptor &torrentDescr, const BitTorrent::AddTorrentParams &params)
{
    const bool hasMetadata = torrentDescr.info().has_value();
    const BitTorrent::InfoHash infoHash = torrentDescr.infoHash();

    if (AddNewTorrentDialog *dialog = m_dialogs.value(infoHash))
    {
        if (hasMetadata)
            dialog->updateMetadata(*torrentDescr.info());

        dialog->setWindowState(dialog->windowState() & ~Qt::WindowMinimized);
        dialog->show();
        dialog->activateWindow();
        dialog->raise();
        return true;
    }

    // Prevent showing the dialog if download is already present
    if (const QPointer<BitTorrent::Torrent> torrent = btSession()->findTorrent(infoHash))
    {
        if (Preferences::instance()->confirmMergeTrackers())
        {
            if (hasMetadata)
            {
                // Trying to set metadata to existing torrent in case if it has none
                torrent->setMetadata(*torrentDescr.info());
            }

            showExistingTorrentDialog(torrentDescr, torrent);
        }
        else
        {
            handleDuplicateTorrent(source, torrentDescr, torrent);
        }

        return false;
    }

    if (!hasMetadata)
        btSession()->downloadMetadata(torrentDescr);

#ifdef Q_OS_MACOS
    const bool attached = false;
#else
    const bool attached = Preferences::instance()->isAddNewTorrentDialogAttached();
#endif

    // By not setting a parent to the "AddNewTorrentDialog", all those dialogs
    // will be displayed on top and will not overlap with the main window.
    auto *dlg = new AddNewTorrentDialog(torrentDescr, params, (attached ? app()->mainWindow() : nullptr));
    // Qt::Window is required to avoid showing only two dialog on top (see #12852).
    // Also improves the general convenience of adding multiple torrents.
    if (!attached)
        dlg->setWindowFlags(Qt::Window);
    else
        dlg->setWindowModality(Qt::WindowModal);

    dlg->setAttribute(Qt::WA_DeleteOnClose);
    m_dialogs[infoHash] = dlg;
    connect(dlg, &AddNewTorrentDialog::torrentAccepted, this
            , [this, source, dlg](const BitTorrent::TorrentDescriptor &torrentDescr, const BitTorrent::AddTorrentParams &addTorrentParams)
    {
        if (dlg->isDoNotDeleteTorrentChecked())
        {
            if (auto torrentFileGuard = releaseTorrentFileGuard(source))
                torrentFileGuard->setAutoRemove(false);
        }

        if (addTorrentToSession(source, torrentDescr, addTorrentParams))
            m_sourcesAddedByUser.insert(source);
    });
    connect(dlg, &AddNewTorrentDialog::torrentRejected, this, [this, source]
    {
        releaseTorrentFileGuard(source);
    });
    connect(dlg, &QDialog::finished, this, [this, infoHash]
    {
        m_dialogs.remove(infoHash);
    });

    adjustDialogGeometry(dlg, app()->mainWindow());
    dlg->show();

    return true;
}
