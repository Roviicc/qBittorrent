/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015  Vladimir Golovnev <glassez@yandex.ru>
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

#include "searchpluginselectdialog.h"

#include <memory>

#include <QDir>
#include <QDropEvent>
#include <QHeaderView>
#include <QImageReader>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QTemporaryDir>

#include "base/global.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/utils/fs.h"
#include "gui/design/dialogframe.h"
#include "gui/design/feedback.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "searchpluginsourcedialog.h"
#include "searchwidget.h"
#include "ui_searchpluginselectdialog.h"

#define SETTINGS_KEY(name) u"SearchPluginSelectDialog/" name

enum PluginColumns
{
    PLUGIN_NAME,
    PLUGIN_VERSION,
    PLUGIN_URL,
    PLUGIN_STATE,
    PLUGIN_ID
};

SearchPluginSelectDialog::SearchPluginSelectDialog(SearchPluginManager *pluginManager, QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::SearchPluginSelectDialog}
    , m_storeDialogSize {SETTINGS_KEY(u"FrameSize"_s)}
    , m_pluginManager {pluginManager}
{
    m_ui->setupUi(this);

    m_ui->pluginsTree->setRootIsDecorated(false);
    m_ui->pluginsTree->hideColumn(PLUGIN_ID);

    m_ui->pluginsTree->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_ui->pluginsTree->header()->setFirstSectionMovable(true);
    m_ui->pluginsTree->header()->setSortIndicator(0, Qt::AscendingOrder);
    connect(m_ui->pluginsTree->header(), &QWidget::customContextMenuRequested, this, &SearchPluginSelectDialog::displayColumnHeaderMenu);

    m_ui->actionUninstall->setIcon(UIThemeManager::instance()->getIcon(u"list-remove"_s));

    connect(m_ui->actionEnable, &QAction::toggled, this, &SearchPluginSelectDialog::enableSelection);
    connect(m_ui->pluginsTree, &QTreeWidget::customContextMenuRequested, this, &SearchPluginSelectDialog::displayContextMenu);
    connect(m_ui->pluginsTree, &QTreeWidget::itemDoubleClicked, this, &SearchPluginSelectDialog::togglePluginState);

    m_ui->actionUninstall->setShortcut(QKeySequence::Delete);
    m_ui->actionUninstall->setShortcutContext(Qt::WidgetShortcut);
    m_ui->pluginsTree->addAction(m_ui->actionUninstall);

    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *installButton = m_ui->buttonBox->addButton(tr("Install a new one"), QDialogButtonBox::ActionRole);
    installButton->setAutoDefault(false);
    connect(installButton, &QAbstractButton::clicked, this, &SearchPluginSelectDialog::showInstallDialog);

    loadSupportedSearchPlugins();
    connect(m_ui->pluginsTree, &QTreeWidget::itemChanged, this, &SearchPluginSelectDialog::handleItemChanged);
    m_ui->pluginsTree->header()->setStretchLastSection(false);
    m_ui->pluginsTree->header()->setSectionResizeMode(PLUGIN_URL, QHeaderView::Stretch);
    m_ui->pluginsTree->setColumnWidth(PLUGIN_NAME, 240);
    m_ui->pluginsTree->setColumnWidth(PLUGIN_VERSION, 76);
    m_ui->pluginsTree->setColumnWidth(PLUGIN_STATE, 76);

    connect(m_pluginManager, &SearchPluginManager::pluginInstalled, this, &SearchPluginSelectDialog::pluginInstalled);
    connect(m_pluginManager, &SearchPluginManager::pluginInstallationFailed, this, &SearchPluginSelectDialog::pluginInstallationFailed);
    connect(m_pluginManager, &SearchPluginManager::pluginUpdated, this, &SearchPluginSelectDialog::pluginUpdated);
    connect(m_pluginManager, &SearchPluginManager::pluginUpdateFailed, this, &SearchPluginSelectDialog::pluginUpdateFailed);
    connect(m_pluginManager, &SearchPluginManager::checkForUpdatesFinished, this, &SearchPluginSelectDialog::checkForUpdatesFinished);
    connect(m_pluginManager, &SearchPluginManager::checkForUpdatesFailed, this, &SearchPluginSelectDialog::checkForUpdatesFailed);

    m_frame = new DialogFrame(this);
    m_frame->addFooterWidget(m_ui->updateButton);

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        m_frame->resize(dialogSize);
}

SearchPluginSelectDialog::~SearchPluginSelectDialog()
{
    m_storeDialogSize = m_frame->size();
    delete m_ui;
}

void SearchPluginSelectDialog::dropEvent(QDropEvent *event)
{
    event->acceptProposedAction();

    QStringList files;
    if (event->mimeData()->hasUrls())
    {
        for (const QUrl &url : asConst(event->mimeData()->urls()))
        {
            if (!url.isEmpty())
            {
                if (url.scheme().compare(u"file", Qt::CaseInsensitive) == 0)
                    files << url.toLocalFile();
                else
                    files << url.toString();
            }
        }
    }
    else
    {
        files = event->mimeData()->text().split(u'\n');
    }

    if (files.isEmpty()) return;

    for (const QString &file : asConst(files))
    {
        qDebug("dropped %s", qUtf8Printable(file));
        startAsyncOp();
        m_pluginManager->installPlugin(file);
    }
}

// Decode if we accept drag 'n drop or not
void SearchPluginSelectDialog::dragEnterEvent(QDragEnterEvent *event)
{
    for (const QString &mime : asConst(event->mimeData()->formats()))
    {
        qDebug("mimeData: %s", qUtf8Printable(mime));
    }

    if (event->mimeData()->hasFormat(u"text/plain"_s) || event->mimeData()->hasFormat(u"text/uri-list"_s))
    {
        event->acceptProposedAction();
    }
}

void SearchPluginSelectDialog::on_updateButton_clicked()
{
    startAsyncOp();
    m_pluginManager->checkForUpdates();
}

void SearchPluginSelectDialog::togglePluginState(QTreeWidgetItem *item, const int column)
{
    // The switch handles its clicks itself
    if (column != PLUGIN_STATE)
        item->setCheckState(PLUGIN_STATE, ((item->checkState(PLUGIN_STATE) == Qt::Checked) ? Qt::Unchecked : Qt::Checked));
}

void SearchPluginSelectDialog::handleItemChanged(QTreeWidgetItem *item, const int column)
{
    if (column != PLUGIN_STATE)
        return;

    const SearchPluginInfo *plugin = m_pluginManager->pluginInfo(item->text(PLUGIN_ID));
    const bool isEnabled = (item->checkState(PLUGIN_STATE) == Qt::Checked);
    if (plugin && (plugin->enabled != isEnabled))
        m_pluginManager->enablePlugin(plugin->name, isEnabled);
}

void SearchPluginSelectDialog::displayContextMenu()
{
    const QList<QTreeWidgetItem *> items = m_ui->pluginsTree->selectedItems();
    if (items.isEmpty())
        return;

    QMenu *myContextMenu = new QMenu(this);
    myContextMenu->setAttribute(Qt::WA_DeleteOnClose);

    const QString firstID = items.first()->text(PLUGIN_ID);
    m_ui->actionEnable->setChecked(m_pluginManager->pluginInfo(firstID)->enabled);
    myContextMenu->addAction(m_ui->actionEnable);
    myContextMenu->addSeparator();
    myContextMenu->addAction(m_ui->actionUninstall);

    myContextMenu->popup(QCursor::pos());
}

void SearchPluginSelectDialog::displayColumnHeaderMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setToolTipsVisible(true);

    QAction *resizeAction = menu->addAction(tr("Resize columns"), this, [this]()
    {
        for (int i = 0, count = m_ui->pluginsTree->header()->count(); i < count; ++i)
        {
            if (!m_ui->pluginsTree->isColumnHidden(i))
                m_ui->pluginsTree->resizeColumnToContents(i);
        }
    });
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}

void SearchPluginSelectDialog::on_actionUninstall_triggered()
{
    bool error = false;
    QStringList removedPlugins;
    // Keeps the files until the message with the Undo button is gone
    const auto backup = std::make_shared<QTemporaryDir>();
    const Path backupPath {backup->path()};
    for (QTreeWidgetItem *item : asConst(m_ui->pluginsTree->selectedItems()))
    {
        const QString id = item->text(PLUGIN_ID);
        for (const Path &filePath : asConst(SearchPluginManager::pluginFiles(id)))
            Utils::Fs::copyFile(filePath, (backupPath / Path(filePath.filename())));
        if (m_pluginManager->uninstallPlugin(id))
        {
            removedPlugins.append(id);
            delete item;
        }
        else
        {
            error = true;
            // Disable it instead
            item->setCheckState(PLUGIN_STATE, Qt::Unchecked);
        }
    }

    if (error)
        QMessageBox::warning(this, tr("Uninstall warning"), tr("Some plugins could not be uninstalled because they are included in qBittorrent. Only the ones you added yourself can be uninstalled.\nThose plugins were disabled."));
    else if (!removedPlugins.isEmpty())
        Toast::showRemoved(this, tr("All selected plugins were uninstalled successfully"), [this, backup, removedPlugins] { restorePlugins(Path(backup->path()), removedPlugins); });
}

void SearchPluginSelectDialog::restorePlugins(const Path &backupPath, const QStringList &names)
{
    for (const QString &fileName : asConst(QDir(backupPath.data()).entryList(QDir::Files)))
        Utils::Fs::copyFile((backupPath / Path(fileName)), (SearchPluginManager::pluginsLocation() / Path(fileName)));

    // The manager reports each plugin that it finds
    for (qsizetype i = 0; i < names.size(); ++i)
        startAsyncOp();
    m_pendingUpdates += names.size();
    m_pluginManager->update();
    for (const QString &name : names)
    {
        if (!m_pluginManager->pluginInfo(name))
        {
            finishAsyncOp();
            finishPluginUpdate();
        }
    }
}

void SearchPluginSelectDialog::enableSelection(const bool enable)
{
    for (QTreeWidgetItem *item : asConst(m_ui->pluginsTree->selectedItems()))
        item->setCheckState(PLUGIN_STATE, (enable ? Qt::Checked : Qt::Unchecked));
}

QList<QTreeWidgetItem*> SearchPluginSelectDialog::findItemsWithUrl(const QString &url)
{
    QList<QTreeWidgetItem*> res;
    res.reserve(m_ui->pluginsTree->topLevelItemCount());

    for (int i = 0; i < m_ui->pluginsTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = m_ui->pluginsTree->topLevelItem(i);
        if (url.startsWith(item->text(PLUGIN_URL), Qt::CaseInsensitive))
            res << item;
    }

    return res;
}

QTreeWidgetItem *SearchPluginSelectDialog::findItemWithID(const QString &id)
{
    for (int i = 0; i < m_ui->pluginsTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = m_ui->pluginsTree->topLevelItem(i);
        if (id == item->text(PLUGIN_ID))
            return item;
    }

    return nullptr;
}

void SearchPluginSelectDialog::loadSupportedSearchPlugins()
{
    // Some clean up first
    m_ui->pluginsTree->clear();
    for (const QString &name : asConst(m_pluginManager->allPlugins()))
        addNewPlugin(name);
}

void SearchPluginSelectDialog::addNewPlugin(const QString &pluginName)
{
    auto *item = new QTreeWidgetItem(m_ui->pluginsTree);
    SearchPluginInfo *plugin = m_pluginManager->pluginInfo(pluginName);
    item->setText(PLUGIN_NAME, plugin->fullName);
    item->setText(PLUGIN_URL, plugin->url);
    item->setText(PLUGIN_ID, plugin->name);
    item->setCheckState(PLUGIN_STATE, (plugin->enabled ? Qt::Checked : Qt::Unchecked));
    // Handle icon
    if (plugin->iconPath.exists())
    {
        // Good, we already have the icon
        item->setData(PLUGIN_NAME, Qt::DecorationRole, QIcon(plugin->iconPath.data()));
    }
    else
    {
        // Icon is missing, we must download it
        using namespace Net;
        DownloadManager::instance()->download(
                DownloadRequest(plugin->url + u"/favicon.ico").saveToFile(true)
                , Preferences::instance()->useProxyForGeneralPurposes(), this, &SearchPluginSelectDialog::iconDownloadFinished);
    }
    item->setText(PLUGIN_VERSION, plugin->version.toString());
}

void SearchPluginSelectDialog::showToast(const QString &text)
{
    Toast::show(this, Toast::Type::Success, text);
}

void SearchPluginSelectDialog::startAsyncOp()
{
    ++m_asyncOps;
    if (m_asyncOps == 1)
        setCursor(QCursor(Qt::WaitCursor));
}

void SearchPluginSelectDialog::finishAsyncOp()
{
    --m_asyncOps;
    if (m_asyncOps == 0)
        setCursor(QCursor(Qt::ArrowCursor));
}

void SearchPluginSelectDialog::finishPluginUpdate()
{
    --m_pendingUpdates;
    if ((m_pendingUpdates == 0) && !m_updatedPlugins.isEmpty())
    {
        m_updatedPlugins.sort(Qt::CaseInsensitive);
        showToast(tr("Plugins installed or updated: %1").arg(m_updatedPlugins.join(u", ")));
        m_updatedPlugins.clear();
    }
}

void SearchPluginSelectDialog::showInstallDialog()
{
    auto *dialog = new SearchPluginSourceDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &SearchPluginSourceDialog::installRequested, this, [this](const QStringList &sources)
    {
        for (const QString &source : sources)
        {
            startAsyncOp();
            m_pluginManager->installPlugin(source);
        }
    });
    dialog->open();
}

void SearchPluginSelectDialog::iconDownloadFinished(const Net::DownloadResult &result)
{
    if (result.status != Net::DownloadStatus::Success)
    {
        qDebug("Could not download favicon: %s, reason: %s", qUtf8Printable(result.url), qUtf8Printable(result.errorString));
        return;
    }

    const Path filePath = result.filePath;

    // Icon downloaded
    QIcon icon {filePath.data()};
    // Detect a non-decodable icon
    QList<QSize> sizes = icon.availableSizes();
    bool invalid = (sizes.isEmpty() || icon.pixmap(sizes.first()).isNull());
    if (!invalid)
    {
        for (QTreeWidgetItem *item : asConst(findItemsWithUrl(result.url)))
        {
            QString id = item->text(PLUGIN_ID);
            SearchPluginInfo *plugin = m_pluginManager->pluginInfo(id);
            if (!plugin) continue;

            const QString ext = result.url.endsWith(u".ico", Qt::CaseInsensitive) ? u".ico"_s : u".png"_s;
            const Path iconPath = SearchPluginManager::pluginsLocation() / Path(id + ext);
            if (Utils::Fs::copyFile(filePath, iconPath))
            {
                // This 2nd check is necessary. Some favicons (eg from piratebay)
                // decode fine without an ext, but fail to do so when appending the ext
                // from the url. Probably a Qt bug.
                QIcon iconWithExt {iconPath.data()};
                QList<QSize> sizesExt = iconWithExt.availableSizes();
                bool invalidExt = (sizesExt.isEmpty() || iconWithExt.pixmap(sizesExt.first()).isNull());
                if (invalidExt)
                {
                    std::ignore = Utils::Fs::removeFile(iconPath);
                    continue;
                }

                item->setData(PLUGIN_NAME, Qt::DecorationRole, iconWithExt);
                m_pluginManager->updateIconPath(plugin);
            }
        }
    }
    // Delete tmp file
    std::ignore = Utils::Fs::removeFile(filePath);
}

void SearchPluginSelectDialog::checkForUpdatesFinished(const QHash<QString, SearchPluginVersion> &updateInfo)
{
    finishAsyncOp();
    if (updateInfo.isEmpty())
    {
        showToast(tr("All your plugins are already up to date."));
        return;
    }

    for (auto i = updateInfo.cbegin(); i != updateInfo.cend(); ++i)
    {
        startAsyncOp();
        ++m_pendingUpdates;
        m_pluginManager->updatePlugin(i.key());
    }
}

void SearchPluginSelectDialog::checkForUpdatesFailed(const QString &reason)
{
    finishAsyncOp();
    QMessageBox::warning(this, tr("Search plugin update"), tr("Sorry, couldn't check for plugin updates. %1").arg(reason));
}

void SearchPluginSelectDialog::pluginInstalled(const QString &name)
{
    addNewPlugin(name);
    finishAsyncOp();
    m_updatedPlugins.append(name);
    finishPluginUpdate();
}

void SearchPluginSelectDialog::pluginInstallationFailed(const QString &name, const QString &reason)
{
    finishAsyncOp();
    QMessageBox::information(this, tr("Search plugin install")
        , tr("Couldn't install \"%1\" search engine plugin. %2").arg(name, reason));
    finishPluginUpdate();
}

void SearchPluginSelectDialog::pluginUpdated(const QString &name)
{
    finishAsyncOp();
    SearchPluginVersion version = m_pluginManager->pluginInfo(name)->version;
    QTreeWidgetItem *item = findItemWithID(name);
    item->setText(PLUGIN_VERSION, version.toString());
    m_updatedPlugins.append(name);
    finishPluginUpdate();
}

void SearchPluginSelectDialog::pluginUpdateFailed(const QString &name, const QString &reason)
{
    finishAsyncOp();
    QMessageBox::information(this, tr("Search plugin update")
        , tr("Couldn't update \"%1\" search engine plugin. %2").arg(name, reason));
    finishPluginUpdate();
}
