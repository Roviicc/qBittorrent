/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2017-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
 * Copyright (C) 2006  Arnaud Demaiziere <arnaud@qbittorrent.org>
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

#include "rsswidget.h"

#include <algorithm>

#include <QClipboard>
#include <QDesktopServices>
#include <QDragMoveEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QRegularExpression>
#include <QShortcut>
#include <QString>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_feed.h"
#include "base/rss/rss_folder.h"
#include "base/rss/rss_session.h"
#include "gui/autoexpandabledialog.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/design/emptystate.h"
#include "gui/design/feedback.h"
#include "gui/design/pageactions.h"
#include "gui/design/pageview.h"
#include "gui/interfaces/iguiapplication.h"
#include "gui/lineedit.h"
#include "gui/transferlistfilterswidgetitem.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "gui/utils/keysequence.h"
#include "articlelistwidget.h"
#include "automatedrssdownloader.h"
#include "feedlistwidget.h"
#include "rssfeeddialog.h"
#include "ui_rsswidget.h"

namespace
{
    void convertRelativeUrlToAbsolute(QString &html, const QString &baseUrl)
    {
        const QRegularExpression rx {uR"(((<a\s+[^>]*?href|<img\s+[^>]*?src)\s*=\s*["'])((https?|ftp|magnet):)?(\/\/[^\/]*)?(\/?[^\/"].*?)(["']))"_s
            , QRegularExpression::CaseInsensitiveOption};

        const QString normalizedBaseUrl = baseUrl.endsWith(u'/') ? baseUrl : (baseUrl + u'/');
        const QUrl url {normalizedBaseUrl};
        const QString defaultScheme = url.scheme();
        QRegularExpressionMatchIterator iter = rx.globalMatch(html);

        while (iter.hasNext())
        {
            const QRegularExpressionMatch match = iter.next();
            const QStringView scheme = match.capturedView(4);
            const QStringView host = match.capturedView(5);
            if (!scheme.isEmpty())
            {
                if (host.isEmpty())
                    break; // invalid URL, should never happen

                // already absolute URL
                continue;
            }

            QStringView relativePath = match.capturedView(6);
            if (relativePath.startsWith(u'/'))
                relativePath.slice(1);

            const QString absoluteUrl = !host.isEmpty()
                    ? QString(defaultScheme + u':' + host) : (normalizedBaseUrl + relativePath);
            const QString fullMatch = match.captured(0);
            const QStringView prefix = match.capturedView(1);
            const QStringView suffix = match.capturedView(7);

            html.replace(fullMatch, (prefix + absoluteUrl + suffix));
        }
    }

    const int FILTER_WIDTH = 220;
    const int FILTER_WIDTH_MIN = 160;
    const int LIST_WIDTH = 360;
    const int TEXT_WIDTH_MAX = 560;
    const int WIDE_ARTICLE_WIDTH = 480;
    const int BANNER_MARGIN = 16;
    const int LINE_HEIGHT_PERCENT = 125;
}

RSSWidget::RSSWidget(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_ui {new Ui::RSSWidget}
    , m_rssFilter {new LineEdit}
{
    m_ui->setupUi(this);

    // Icons
    m_ui->actionCopyFeedURL->setIcon(UIThemeManager::instance()->getIcon(u"edit-copy"_s));
    m_ui->actionDelete->setIcon(UIThemeManager::instance()->getIcon(u"edit-clear"_s));
    m_ui->actionDownloadTorrent->setIcon(UIThemeManager::instance()->getIcon(u"torrent-download"_s, u"downloading"_s));
    m_ui->actionEditFeed->setIcon(UIThemeManager::instance()->getIcon(u"edit-rename"_s));
    m_ui->actionMarkItemsRead->setIcon(UIThemeManager::instance()->getIcon(u"task-complete"_s, u"mail-mark-read"_s));
    m_ui->actionNewFolder->setIcon(UIThemeManager::instance()->getIcon(u"folder-new"_s));
    m_ui->actionNewSubscription->setIcon(UIThemeManager::instance()->getIcon(u"list-add"_s));
    m_ui->actionOpenNewsURL->setIcon(UIThemeManager::instance()->getIcon(u"open-url"_s, u"application-url"_s));
    m_ui->actionRename->setIcon(UIThemeManager::instance()->getIcon(u"edit-rename"_s));
    m_ui->actionUpdate->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
    m_ui->actionUpdateAllFeeds->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
    m_ui->downloadButton->setIcon(Design::icon(u"download"_s, Design::Token::TextOnFill));
    m_ui->openButton->setIcon(Design::icon(u"external-link"_s, Design::Token::TextPrimary));

    m_ui->titleLabel->setFont(Design::font(Design::TextStyle::PageTitle));

    createSidebarContent();
    createHeaderActions();
    createEmptyStates();

    connect(m_rssFilter, &QLineEdit::textChanged, this, &RSSWidget::handleRSSFilterTextChanged);
    connect(m_ui->articleListWidget, &ArticleListWidget::customContextMenuRequested, this, &RSSWidget::displayItemsListMenu);
    connect(m_ui->articleListWidget, &ArticleListWidget::itemSelectionChanged, this, &RSSWidget::handleArticleSelectionChanged);
    connect(m_ui->articleListWidget, &ArticleListWidget::countChanged, this, &RSSWidget::updateArticleListState);
    connect(m_ui->articleListWidget, &ArticleListWidget::itemDoubleClicked, this, &RSSWidget::downloadSelectedTorrents);
    connect(m_ui->downloadButton, &QAbstractButton::clicked, this, &RSSWidget::downloadSelectedTorrents);
    connect(m_ui->openButton, &QAbstractButton::clicked, this, &RSSWidget::openSelectedArticlesUrls);

    connect(m_feedListWidget, &QAbstractItemView::doubleClicked, this, &RSSWidget::renameSelectedRSSItem);
    connect(m_feedListWidget, &QTreeWidget::currentItemChanged, this, &RSSWidget::handleCurrentFeedItemChanged);
    connect(m_feedListWidget, &QWidget::customContextMenuRequested, this, &RSSWidget::displayRSSListMenu);
    loadFoldersOpenState();

    const auto *editHotkey = new QShortcut(Qt::Key_F2, m_feedListWidget, nullptr, nullptr, Qt::WidgetShortcut);
    connect(editHotkey, &QShortcut::activated, this, &RSSWidget::renameSelectedRSSItem);
    const auto *deleteHotkey = new QShortcut(Utils::KeySequence::deleteItem(), m_feedListWidget, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, &RSSWidget::deleteSelectedItems);

    // Feeds list actions
    connect(m_ui->actionDelete, &QAction::triggered, this, &RSSWidget::deleteSelectedItems);
    connect(m_ui->actionRename, &QAction::triggered, this, &RSSWidget::renameSelectedRSSItem);
    connect(m_ui->actionEditFeed, &QAction::triggered, this, &RSSWidget::editSelectedRSSFeed);
    connect(m_ui->actionUpdate, &QAction::triggered, this, &RSSWidget::refreshSelectedItems);
    connect(m_ui->actionNewFolder, &QAction::triggered, this, &RSSWidget::askNewFolder);
    connect(m_ui->actionNewSubscription, &QAction::triggered, this, &RSSWidget::addSubscription);
    connect(m_ui->actionUpdateAllFeeds, &QAction::triggered, this, &RSSWidget::refreshAllFeeds);
    connect(m_ui->actionCopyFeedURL, &QAction::triggered, this, &RSSWidget::copySelectedFeedsURL);
    connect(m_ui->actionMarkItemsRead, &QAction::triggered, this, &RSSWidget::markSelectedItemsRead);

    // News list actions
    connect(m_ui->actionOpenNewsURL, &QAction::triggered, this, &RSSWidget::openSelectedArticlesUrls);
    connect(m_ui->actionDownloadTorrent, &QAction::triggered, this, &RSSWidget::downloadSelectedTorrents);

    m_ui->splitterMain->setStretchFactor(0, 0);
    m_ui->splitterMain->setStretchFactor(1, 1);
    restoreSlidersPosition();
    connect(m_ui->splitterMain, &QSplitter::splitterMoved, this, [this]
    {
        m_isSplitterMoved = true;
        saveSlidersPosition();
        updateArticleLayout();
    });

    m_disabledBanner = new Banner(Banner::Type::Info);
    m_disabledBanner->setText(tr("Fetching of RSS feeds is disabled now! You can enable it in application settings."));
    connect(m_disabledBanner->addButton(tr("Enable fetching RSS feeds")), &QAbstractButton::clicked, this, []
    {
        RSS::Session::instance()->setProcessingEnabled(true);
    });
    m_errorBanner = new Banner(Banner::Type::Error);
    m_errorButton = m_errorBanner->addButton(tr("Update"));
    connect(m_errorButton, &QAbstractButton::clicked, this, [this]
    {
        for (RSS::Feed *feed : asConst(failedFeeds()))
            feed->refresh();
    });
    m_ui->bannersLayout->addWidget(m_disabledBanner);
    m_ui->bannersLayout->addWidget(m_errorBanner);

    const auto *session = RSS::Session::instance();
    connect(session, &RSS::Session::processingStateChanged, this, &RSSWidget::updateBanners);
    connect(session, &RSS::Session::feedStateChanged, this, &RSSWidget::updateBanners);
    connect(session->rootFolder(), &RSS::Folder::unreadCountChanged, this, &RSSWidget::handleUnreadCountChanged);
    // The feeds change after these signals, so the page is updated later
    connect(session, &RSS::Session::itemAdded, this, &RSSWidget::updatePage, Qt::QueuedConnection);
    connect(session, &RSS::Session::itemPathChanged, this, &RSSWidget::updatePage, Qt::QueuedConnection);
    connect(session, &RSS::Session::itemAboutToBeRemoved, this, &RSSWidget::updatePage, Qt::QueuedConnection);

    connect(app->addTorrentManager(), &GUIAddTorrentManager::addTorrentFailed, this, &RSSWidget::handleAddTorrentFailed);
    connect(app->addTorrentManager(), &GUIAddTorrentManager::torrentAdded, this, [this](const QString &source)
    {
        m_requestedTorrents.remove(source);
    });

    m_ui->textBrowser->installEventFilter(this);
    m_ui->textBrowser->setOpenLinks(false);
    m_ui->textBrowser->setFont(Design::font(Design::TextStyle::Body));
    m_ui->textBrowser->document()->setDocumentMargin(0);
    m_ui->textBrowser->setLineWrapMode(QTextEdit::FixedPixelWidth);

    connect(m_ui->textBrowser, &QTextBrowser::anchorClicked, this, [app](const QUrl &link)
    {
        const QString urlStr = link.toString();
        if ((Net::DownloadManager::hasSupportedScheme(urlStr) && link.path().endsWith(u".torrent"))
                || (link.scheme() == u"magnet"))
        {
            app->addTorrentManager()->addTorrent(urlStr);
        }
        else
        {
            QDesktopServices::openUrl(link);
        }
    });

    m_feedListWidget->setCurrentItem(m_feedListWidget->stickyItemUnreadArticles());
    updatePage();
}

RSSWidget::~RSSWidget()
{
    saveFoldersOpenState();

    delete m_downloader;
    delete m_headerActions;
    delete m_sidebarContent;
    delete m_ui;
}

PageView RSSWidget::currentView() const
{
    PageView view {.title = tr("RSS")};
    if (m_downloader)
    {
        view.title = tr("RSS Downloader");
        view.isSubpage = true;
        view.actions = m_downloader->headerActions();
        return view;
    }

    if (m_ui->stack->currentWidget() == m_noFeedsState)
        return view;

    QTreeWidgetItem *feedItem = m_feedListWidget->currentItem();
    const RSS::Item *rssItem = m_feedListWidget->getRSSItem(feedItem);
    if (feedItem)
        view.title = feedItem->text(0);
    if (rssItem)
        view.count = rssItem->unreadCount();
    view.actions = m_headerActions;
    view.sidebarContent = m_sidebarContent;
    return view;
}

void RSSWidget::showDownloader()
{
    if (m_downloader)
        return;

    m_downloader = new AutomatedRssDownloader(this);
    m_ui->stack->addWidget(m_downloader);
    m_ui->stack->setCurrentWidget(m_downloader);
    emit viewChanged();
}

void RSSWidget::goBack()
{
    // The downloader saves the current rule when it is deleted
    delete m_downloader;
    updatePage();
}

void RSSWidget::createSidebarContent()
{
    m_sidebarContent = new QWidget;
    m_feedListWidget = new FeedListWidget(m_sidebarContent);
    auto *group = new TransferListFiltersWidgetItem(FeedListWidget::tr("RSS feeds"), m_feedListWidget, m_sidebarContent);
    auto *layout = new QVBoxLayout(m_sidebarContent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(group, 1);
    layout->addStretch(0);
    connect(group, &TransferListFiltersWidgetItem::toggled, layout, [layout](const bool checked)
    {
        layout->setStretch(0, (checked ? 1 : 0));
        layout->setStretch(1, (checked ? 0 : 1));
    });
    group->setChecked(true);
    m_sidebarContent->hide();
}

void RSSWidget::createHeaderActions()
{
    m_headerActions = new PageActions;

    m_rssFilter->setProperty("search", true);
    m_rssFilter->setPlaceholderText(tr("Filter feed items..."));
    m_rssFilter->setAccessibleName(tr("Filter feed items..."));
    m_rssFilter->setFixedHeight(Design::Size::CONTROL);
    m_rssFilter->setMinimumWidth(FILTER_WIDTH_MIN);
    m_rssFilter->setMaximumWidth(FILTER_WIDTH);
    m_headerActions->addWidget(m_rssFilter);

    m_headerActions->addActionButton(m_ui->actionMarkItemsRead, u"check"_s);

    auto *updateAllAction = new QAction(tr("Update all"), this);
    updateAllAction->setToolTip(tr("Refresh RSS streams"));
    connect(updateAllAction, &QAction::triggered, this, &RSSWidget::refreshAllFeeds);
    m_headerActions->addActionButton(updateAllAction, u"refresh"_s);

    auto *downloaderAction = new QAction(tr("RSS Downloader..."), this);
    downloaderAction->setIconText(downloaderAction->text());
    connect(downloaderAction, &QAction::triggered, this, &RSSWidget::showDownloader);
    m_headerActions->addActionButton(downloaderAction, u"sliders"_s);

    m_headerActions->addActionButton(m_ui->actionNewSubscription, u"plus"_s, {});
    m_headerActions->hide();
}

void RSSWidget::createEmptyStates()
{
    m_noFeedsState = new EmptyState(u"rss"_s);
    m_noFeedsState->setTitle(tr("No RSS feeds yet"));
    m_noFeedsState->setText(tr("Add a feed to see its articles here."));
    connect(m_noFeedsState->addButton(u"plus"_s, tr("New subscription"), true), &QAbstractButton::clicked, this, &RSSWidget::addSubscription);
    m_ui->stack->addWidget(m_noFeedsState);

    m_noArticlesState = new EmptyState(u"check-circle"_s);
    m_ui->listStack->addWidget(m_noArticlesState);

    m_noSelectionState = new EmptyState(u"file-text"_s);
    m_noSelectionState->setTitle(tr("Select an article to read it"));
    m_ui->articleStack->addWidget(m_noSelectionState);
}

// display a right-click menu
void RSSWidget::displayRSSListMenu(const QPoint &pos)
{
    if (!m_feedListWidget->indexAt(pos).isValid())
        // No item under the mouse, clear selection
        m_feedListWidget->clearSelection();

    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    const QList<QTreeWidgetItem *> selectedItems = m_feedListWidget->selectedItems();
    if (!selectedItems.isEmpty())
    {
        menu->addAction(m_ui->actionUpdate);
        menu->addAction(m_ui->actionMarkItemsRead);
        menu->addSeparator();

        if (selectedItems.size() == 1)
        {
            QTreeWidgetItem *selectedItem = selectedItems.first();
            if (!m_feedListWidget->isStickyItem(selectedItem))
            {
                menu->addAction(m_ui->actionRename);
                if (m_feedListWidget->isFeed(selectedItem))
                    menu->addAction(m_ui->actionEditFeed);
                menu->addAction(m_ui->actionDelete);
                menu->addSeparator();
                if (m_feedListWidget->isFolder(selectedItem))
                    menu->addAction(m_ui->actionNewFolder);
            }
        }
        else
        {
            menu->addAction(m_ui->actionDelete);
            menu->addSeparator();
        }

        menu->addAction(m_ui->actionNewSubscription);

        if (m_feedListWidget->isFeed(selectedItems.first()))
        {
            menu->addSeparator();
            menu->addAction(m_ui->actionCopyFeedURL);
        }
    }
    else
    {
        menu->addAction(m_ui->actionNewSubscription);
        menu->addAction(m_ui->actionNewFolder);
        menu->addSeparator();
        menu->addAction(m_ui->actionUpdateAllFeeds);
    }

    menu->popup(QCursor::pos());
}

void RSSWidget::displayItemsListMenu()
{
    bool hasTorrent = false;
    bool hasLink = false;
    for (const QListWidgetItem *item : asConst(m_ui->articleListWidget->selectedItems()))
    {
        auto *article = item->data(Qt::UserRole).value<RSS::Article *>();
        Q_ASSERT(article);

        if (!article->torrentUrl().isEmpty())
            hasTorrent = true;
        if (!article->link().isEmpty())
            hasLink = true;
        if (hasTorrent && hasLink)
            break;
    }

    QMenu *myItemListMenu = new QMenu(this);
    myItemListMenu->setAttribute(Qt::WA_DeleteOnClose);

    if (hasTorrent)
        myItemListMenu->addAction(m_ui->actionDownloadTorrent);
    if (hasLink)
        myItemListMenu->addAction(m_ui->actionOpenNewsURL);

    if (!myItemListMenu->isEmpty())
        myItemListMenu->popup(QCursor::pos());
}

void RSSWidget::askNewFolder()
{
    // Determine destination folder for new item
    QTreeWidgetItem *destItem = nullptr;
    QList<QTreeWidgetItem *> selectedItems = m_feedListWidget->selectedItems();
    if (!selectedItems.empty())
    {
        destItem = selectedItems.first();
        if (!m_feedListWidget->isFolder(destItem))
            destItem = destItem->parent();
    }
    // Consider the case where the user clicked on All/Unread item
    RSS::Folder *rssDestFolder = ((!destItem || m_feedListWidget->isStickyItem(destItem))
            ? RSS::Session::instance()->rootFolder()
            : qobject_cast<RSS::Folder *>(m_feedListWidget->getRSSItem(destItem)));

    RSS::Folder *newFolder = nullptr;
    const std::optional<QString> newName = AutoExpandableDialog::getValidText(this, tr("Please choose a folder name"), tr("Folder name:"), tr("New folder")
            , [rssDestFolder, &newFolder](const QString &text) -> QString
    {
        const QString name = text.trimmed();
        if (name.isEmpty())
            return {};
        const nonstd::expected<RSS::Folder *, QString> result = RSS::Session::instance()->addFolder(RSS::Item::joinPath(rssDestFolder->path(), name));
        if (!result)
            return result.error();
        newFolder = result.value();
        return {};
    });
    if (!newName || !newFolder)
        return;

    // Expand destination folder to display new feed
    if (destItem && !m_feedListWidget->isStickyItem(destItem))
        destItem->setExpanded(true);
    // As new RSS items are added synchronously, we can do the following here.
    m_feedListWidget->setCurrentItem(m_feedListWidget->mapRSSItem(newFolder));
}

// add a stream by a button
void RSSWidget::addSubscription()
{
    // Determine destination folder for new item
    QTreeWidgetItem *destItem = nullptr;
    QList<QTreeWidgetItem *> selectedItems = m_feedListWidget->selectedItems();
    if (!selectedItems.empty())
    {
        destItem = selectedItems.first();
        if (!m_feedListWidget->isFolder(destItem))
            destItem = destItem->parent();
    }
    // Consider the case where the user clicked on All/Unread item
    RSS::Folder *destFolder = ((!destItem || m_feedListWidget->isStickyItem(destItem))
            ? RSS::Session::instance()->rootFolder()
            : qobject_cast<RSS::Folder *>(m_feedListWidget->getRSSItem(destItem)));

    // Ask for feed URL
    const QString clipText = qApp->clipboard()->text();
    const QString defaultURL = Net::DownloadManager::hasSupportedScheme(clipText) ? clipText : u"https://"_s;

    RSS::Feed *newFeed = nullptr;
    RSSFeedDialog dialog {this};
    dialog.setFeedURL(defaultURL);
    dialog.setWindowTitle(tr("New subscription"));
    dialog.setValidator([&dialog, &newFeed, destFolder]
    {
        const QString feedURL = dialog.feedURL();
        const QString feedPath = RSS::Item::joinPath(destFolder->path(), feedURL);
        const nonstd::expected<RSS::Feed *, QString> result = RSS::Session::instance()->addFeed(feedURL, feedPath, dialog.refreshInterval());
        if (!result)
            return result.error();
        newFeed = result.value();
        return QString();
    });
    dialog.exec();

    if (!newFeed)
        return;

    // Expand destination folder to display new feed
    if (destItem && !m_feedListWidget->isStickyItem(destItem))
        destItem->setExpanded(true);
    // As new RSS items are added synchronously, we can do the following here.
    m_feedListWidget->setCurrentItem(m_feedListWidget->mapRSSItem(newFeed));
}

void RSSWidget::deleteSelectedItems()
{
    const QList<QTreeWidgetItem *> selectedItems = m_feedListWidget->selectedItems();
    if (selectedItems.isEmpty())
        return;
    if ((selectedItems.size() == 1) && m_feedListWidget->isStickyItem(selectedItems.first()))
        return;

    QMessageBox::StandardButton answer = QMessageBox::question(
                this, tr("Deletion confirmation"), tr("Are you sure you want to delete the selected RSS feeds?")
                , QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::No)
        return;

    for (QTreeWidgetItem *item : selectedItems)
    {
        if (!m_feedListWidget->isStickyItem(item))
            std::ignore = RSS::Session::instance()->removeItem(m_feedListWidget->itemPath(item));
    }
}

void RSSWidget::loadFoldersOpenState()
{
    const QStringList openedFolders = Preferences::instance()->getRssOpenFolders();
    for (const QString &varPath : openedFolders)
    {
        QTreeWidgetItem *parent = nullptr;
        for (const QString &name : asConst(varPath.split(u'\\')))
        {
            int nbChildren = (parent ? parent->childCount() : m_feedListWidget->topLevelItemCount());
            for (int i = 0; i < nbChildren; ++i)
            {
                QTreeWidgetItem *child = (parent ? parent->child(i) : m_feedListWidget->topLevelItem(i));
                if (m_feedListWidget->getRSSItem(child)->name() == name)
                {
                    parent = child;
                    parent->setExpanded(true);
                    break;
                }
            }
        }
    }
}

void RSSWidget::saveFoldersOpenState()
{
    QStringList openedFolders;
    for (QTreeWidgetItem *item : asConst(m_feedListWidget->getAllOpenedFolders()))
        openedFolders << m_feedListWidget->itemPath(item);
    Preferences::instance()->setRssOpenFolders(openedFolders);
}

void RSSWidget::refreshAllFeeds()
{
    RSS::Session::instance()->rootFolder()->refresh();
}

void RSSWidget::requestTorrent(const QString &url)
{
    m_requestedTorrents.insert(url);
    app()->addTorrentManager()->addTorrent(url);
}

void RSSWidget::handleAddTorrentFailed(const QString &source, const QString &reason)
{
    // The automatic downloads of the rules are only in the log
    if (!m_requestedTorrents.remove(source) || !isVisible())
        return;

    auto *toast = Toast::show(window(), Toast::Type::Error, tr("The torrent could not be added. %1", "%1 is the reason").arg(reason), tr("Try again"));
    connect(toast, &Toast::actionTriggered, this, [this, source] { requestTorrent(source); });
}

void RSSWidget::downloadSelectedTorrents()
{
    qsizetype badURLCount = 0;
    QString articleTitle;
    for (QListWidgetItem *item : asConst(m_ui->articleListWidget->selectedItems()))
    {
        auto *article = item->data(Qt::UserRole).value<RSS::Article *>();
        Q_ASSERT(article);

        // Mark as read
        article->markAsRead();

        const QString torrentURL = article->torrentUrl();
        if (!RSS::Article::isSupportedTorrentURL(torrentURL))
        {
            if (badURLCount == 0)
                articleTitle = article->title();
            ++badURLCount;

            LogMsg(tr("Blocked adding torrent from RSS article. Unsupported torrent URL."
                      " Only HTTP(S) URLs, magnet URIs and info hashes are supported."
                      " Article: \"%1\". URL: \"%2\".")
                    .arg(article->title(), torrentURL), Log::WARNING);
            continue;
        }

        requestTorrent(torrentURL);
    }

    if (badURLCount > 0)
    {
        QString message = tr("Blocked adding torrent from RSS article. The following article has an unsupported torrent URL and it may be malicious behaviour:\n%1").arg(articleTitle);
        if (badURLCount > 1)
            message.append(u"\n" + tr("There are %1 more articles with the same issue.").arg(badURLCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
}

// open the url of the selected RSS articles in the Web browser
void RSSWidget::openSelectedArticlesUrls()
{
    qsizetype emptyLinkCount = 0;
    qsizetype badLinkCount = 0;
    QString articleTitle;
    for (QListWidgetItem *item : asConst(m_ui->articleListWidget->selectedItems()))
    {
        auto *article = item->data(Qt::UserRole).value<RSS::Article *>();
        Q_ASSERT(article);

        article->markAsRead();

        const QString articleLink = article->link();
        const QUrl articleLinkURL {articleLink};
        if (articleLinkURL.isEmpty()) [[unlikely]]
        {
            if (articleTitle.isEmpty())
                articleTitle = article->title();
            ++emptyLinkCount;
        }
        else if (articleLinkURL.isLocalFile()) [[unlikely]]
        {
            if (badLinkCount == 0)
                articleTitle = article->title();
            ++badLinkCount;

            LogMsg(tr("Blocked opening RSS article URL. URL pointing to local file might be malicious behaviour. Article: \"%1\". URL: \"%2\".")
                    .arg(article->title(), articleLink), Log::WARNING);
        }
        else [[likely]]
        {
            QDesktopServices::openUrl(articleLinkURL);
        }
    }

    if (badLinkCount > 0)
    {
        QString message = tr("Blocked opening RSS article URL. The following article URL is pointing to local file and it may be malicious behaviour:\n%1").arg(articleTitle);
        if (badLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more articles with the same issue.").arg(badLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
    else if (emptyLinkCount > 0)
    {
        QString message = tr("The following article has no news URL provided:\n%1").arg(articleTitle);
        if (emptyLinkCount > 1)
            message.append(u"\n" + tr("There are %1 more articles with the same issue.").arg(emptyLinkCount - 1));
        QMessageBox::warning(this, u"qBittorrent"_s, message, QMessageBox::Ok);
    }
}

void RSSWidget::renameSelectedRSSItem()
{
    QList<QTreeWidgetItem *> selectedItems = m_feedListWidget->selectedItems();
    if (selectedItems.size() != 1) return;

    QTreeWidgetItem *item = selectedItems.first();
    if (m_feedListWidget->isStickyItem(item))
        return;

    RSS::Item *rssItem = m_feedListWidget->getRSSItem(item);
    const QString parentPath = RSS::Item::parentPath(rssItem->path());
    AutoExpandableDialog::getValidText(this, tr("Please choose a new name for this RSS feed"), tr("New feed name:"), rssItem->name()
            , [rssItem, &parentPath](const QString &text) -> QString
    {
        const nonstd::expected<void, QString> result = RSS::Session::instance()->moveItem(rssItem, RSS::Item::joinPath(parentPath, text));
        return result ? QString() : result.error();
    });
}

void RSSWidget::editSelectedRSSFeed()
{
    QList<QTreeWidgetItem *> selectedItems = m_feedListWidget->selectedItems();
    if (selectedItems.size() != 1)
        return;

    QTreeWidgetItem *item = selectedItems.first();
    RSS::Feed *rssFeed = qobject_cast<RSS::Feed *>(m_feedListWidget->getRSSItem(item));
    Q_ASSERT(rssFeed);
    if (!rssFeed) [[unlikely]]
        return;

    auto *dialog = new RSSFeedDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFeedURL(rssFeed->url());
    dialog->setRefreshInterval(rssFeed->refreshInterval());
    dialog->setValidator([dialog, rssFeed = QPointer<RSS::Feed>(rssFeed)]() -> QString
    {
        if (!rssFeed)
            return {};
        const nonstd::expected<void, QString> result = RSS::Session::instance()->setFeedURL(rssFeed, dialog->feedURL());
        if (!result)
            return result.error();
        rssFeed->setRefreshInterval(dialog->refreshInterval());
        return {};
    });
    dialog->open();
}

void RSSWidget::refreshSelectedItems()
{
    for (QTreeWidgetItem *item : asConst(m_feedListWidget->selectedItems()))
    {
        if ((item == m_feedListWidget->stickyItemAllArticles())
            || (item == m_feedListWidget->stickyItemUnreadArticles()))
        {
            refreshAllFeeds();
            return;
        }

        m_feedListWidget->getRSSItem(item)->refresh();
    }
}

void RSSWidget::copySelectedFeedsURL()
{
    QStringList URLs;
    for (QTreeWidgetItem *item : asConst(m_feedListWidget->selectedItems()))
    {
        if (auto *feed = qobject_cast<RSS::Feed *>(m_feedListWidget->getRSSItem(item)))
            URLs << feed->url();
    }
    qApp->clipboard()->setText(URLs.join(u'\n'));
}

void RSSWidget::handleCurrentFeedItemChanged(QTreeWidgetItem *currentItem)
{
    m_ui->articleListWidget->setRSSItem(m_feedListWidget->getRSSItem(currentItem)
        , (currentItem == m_feedListWidget->stickyItemUnreadArticles())
        , m_rssFilter->text());
    updateBanners();
    emit viewChanged();
}

void RSSWidget::markSelectedItemsRead()
{
    for (QTreeWidgetItem *item : asConst(m_feedListWidget->selectedItems()))
    {
        m_feedListWidget->getRSSItem(item)->markAsRead();
        if ((item == m_feedListWidget->stickyItemAllArticles())
            || (item == m_feedListWidget->stickyItemUnreadArticles()))
        {
            break; // all items was read
        }
    }
}

// display a news
void RSSWidget::handleArticleSelectionChanged()
{
    const QList<QListWidgetItem *> selectedItems = m_ui->articleListWidget->selectedItems();
    QListWidgetItem *currentItem = m_ui->articleListWidget->currentItem();
    if (!selectedItems.contains(currentItem))
        currentItem = selectedItems.value(0);

    if (!currentItem)
    {
        m_ui->textBrowser->clear();
        // An empty list already tells what is missing
        m_noSelectionState->setVisible(m_ui->articleListWidget->count() > 0);
        m_ui->articleStack->setCurrentWidget(m_noSelectionState);
        return;
    }

    RSS::Article *article = m_ui->articleListWidget->getRSSArticle(currentItem);
    Q_ASSERT(article);
    const bool hasTorrent = std::ranges::any_of(selectedItems, [](const QListWidgetItem *item)
    {
        return !item->data(Qt::UserRole).value<RSS::Article *>()->torrentUrl().isEmpty();
    });
    m_ui->downloadButton->setVisible(hasTorrent);
    m_ui->openButton->setVisible(!article->link().isEmpty());
    m_ui->articleStack->setCurrentWidget(m_ui->articlePage);
    renderArticle(article);
    updateArticleLayout();
    article->markAsRead();
}

void RSSWidget::saveSlidersPosition()
{
    Preferences::instance()->setRssMainSplitterState(m_ui->splitterMain->saveState());
}

void RSSWidget::restoreSlidersPosition()
{
    const QByteArray state = Preferences::instance()->getRssMainSplitterState();
    m_isSplitterMoved = !state.isEmpty() && m_ui->splitterMain->restoreState(state);
}

void RSSWidget::updateRefreshInterval(int val) const
{
    RSS::Session::instance()->setRefreshInterval(val);
}

QList<RSS::Feed *> RSSWidget::failedFeeds() const
{
    RSS::Item *currentItem = m_feedListWidget->getRSSItem(m_feedListWidget->currentItem());
    if (!currentItem)
        return {};

    QList<RSS::Feed *> feeds;
    for (RSS::Feed *feed : asConst(RSS::Session::instance()->feeds()))
    {
        const bool isIncluded = (currentItem == RSS::Session::instance()->rootFolder()) || (currentItem == feed)
                || feed->path().startsWith(currentItem->path() + RSS::Item::PathSeparator);
        if (isIncluded && feed->hasError())
            feeds.append(feed);
    }
    return feeds;
}

void RSSWidget::updateBanners()
{
    const QList<RSS::Feed *> feeds = failedFeeds();
    if (feeds.size() == 1)
    {
        const RSS::Feed *feed = feeds.first();
        QString reason = feed->lastError();
        if (!reason.isEmpty() && !reason.endsWith(u'.'))
            reason += u'.';
        m_errorBanner->setText(tr("The feed “%1” could not be loaded. %2", "%2 is the reason").arg(Utils::Gui::breakableName(feed->name()), reason).trimmed());
    }
    else if (!feeds.isEmpty())
    {
        m_errorBanner->setText(tr("%1 feeds could not be loaded.").arg(feeds.size()));
    }

    m_errorButton->setEnabled(std::ranges::none_of(feeds, &RSS::Feed::isLoading));
    m_errorBanner->setVisible(!feeds.isEmpty());
    const bool isDisabled = !RSS::Session::instance()->isProcessingEnabled();
    m_disabledBanner->setVisible(isDisabled);
    const int margin = (isDisabled || !feeds.isEmpty()) ? BANNER_MARGIN : 0;
    m_ui->bannersLayout->setContentsMargins(BANNER_MARGIN, margin, BANNER_MARGIN, 0);
}

void RSSWidget::updateArticleListState()
{
    const bool isEmpty = (m_ui->articleListWidget->count() == 0);
    if (isEmpty)
    {
        const QString filter = m_rssFilter->text();
        const bool isUnreadList = (m_feedListWidget->currentItem() == m_feedListWidget->stickyItemUnreadArticles());
        m_noArticlesState->setIcon(!filter.isEmpty() ? u"search"_s : (isUnreadList ? u"check-circle"_s : u"rss"_s));
        m_noArticlesState->setTitle(!filter.isEmpty() ? tr("No articles match “%1”.").arg(filter)
                : (isUnreadList ? tr("No unread articles") : tr("No articles")));
    }
    m_ui->listStack->setCurrentWidget(isEmpty ? static_cast<QWidget *>(m_noArticlesState) : m_ui->listPage);
    handleArticleSelectionChanged();
}

void RSSWidget::updatePage()
{
    const bool hasFeeds = !RSS::Session::instance()->rootFolder()->items().isEmpty();
    if (!m_downloader)
        m_ui->stack->setCurrentWidget(hasFeeds ? m_ui->readerPage : static_cast<QWidget *>(m_noFeedsState));
    if (hasFeeds && !m_feedListWidget->currentItem())
        m_feedListWidget->setCurrentItem(m_feedListWidget->stickyItemUnreadArticles());

    updateBanners();
    updateArticleListState();
    emit viewChanged();
}

void RSSWidget::updateArticleLayout()
{
    const int paneWidth = m_ui->articleStack->width();
    const bool isWide = (paneWidth >= WIDE_ARTICLE_WIDTH);
    const int margin = isWide ? 40 : 20;
    m_ui->articleLayout->setContentsMargins(margin, (isWide ? 32 : 20), 0, 0);
    const int textWidth = qBound(1, (paneWidth - (2 * margin)), TEXT_WIDTH_MAX);
    for (QLabel *label : {m_ui->titleLabel, m_ui->infoLabel})
        label->setContentsMargins(0, 0, qMax(0, (paneWidth - margin - textWidth)), 0);
    m_ui->textBrowser->setLineWrapColumnOrWidth(textWidth);
}

void RSSWidget::resizeEvent(QResizeEvent *event)
{
    GUIApplicationComponent::resizeEvent(event);
    if (!m_isSplitterMoved)
    {
        const int listWidth = qBound(200, (width() * 2 / 5), LIST_WIDTH);
        m_ui->splitterMain->setSizes({listWidth, (width() - listWidth)});
    }
    updateArticleLayout();
}

void RSSWidget::handleUnreadCountChanged()
{
    emit unreadCountUpdated(RSS::Session::instance()->rootFolder()->unreadCount());
    emit viewChanged();
}

void RSSWidget::handleRSSFilterTextChanged(const QString &newFilter)
{
    QTreeWidgetItem *currentItem = m_feedListWidget->currentItem();
    m_ui->articleListWidget->setRSSItem(m_feedListWidget->getRSSItem(currentItem)
        , (currentItem == m_feedListWidget->stickyItemUnreadArticles())
        , newFilter);
}

bool RSSWidget::eventFilter(QObject *obj, QEvent *event)
{
    if ((obj == m_ui->textBrowser) && (event->type() == QEvent::PaletteChange)
        && (m_ui->articleStack->currentWidget() == m_ui->articlePage))
    {
        // The text has the colors of the palette in it
        handleArticleSelectionChanged();
    }

    return false;
}

void RSSWidget::renderArticle(const RSS::Article *article) const
{
    Q_ASSERT(article);

    const QString articleLink = article->link();
    m_ui->titleLabel->setText(Utils::Gui::breakableName(article->title().simplified()));

    const QString labelColor = Design::color(Design::Token::TextSecondary).name();
    QStringList info;
    const auto addInfo = [&info, &labelColor](const QString &label, const QString &value)
    {
        info.append(u"<span style='color: %1;'>%2</span>&nbsp;%3"_s.arg(labelColor, label.trimmed(), value.toHtmlEscaped()));
    };
    if (const QDateTime articleDate = article->date(); articleDate.isValid())
        addInfo(tr("Date: "), QLocale::system().toString(articleDate.toLocalTime(), QLocale::ShortFormat).replace(u' ', QChar::Nbsp));
    addInfo(tr("Feed: "), article->feed()->name());
    if (const QString articleAuthor = article->author(); !articleAuthor.isEmpty())
        addInfo(tr("Author: "), articleAuthor);
    m_ui->infoLabel->setText(info.join(u"&nbsp;&nbsp;&nbsp; "_s));

    QString html;
    if (QString description = article->description(); Qt::mightBeRichText(description))
    {
        html += description;
    }
    else
    {
        QRegularExpression rx;
        // If description is plain text, replace BBCode tags with HTML and keep its line breaks
        rx.setPatternOptions(QRegularExpression::InvertedGreedinessOption
                             | QRegularExpression::CaseInsensitiveOption);

        rx.setPattern(u"\\[img\\](.+)\\[/img\\]"_s);
        description.replace(rx, u"<img src=\"\\1\">"_s);

        rx.setPattern(u"\\[url=(\")?(.+)\\1\\]"_s);
        description.replace(rx, u"<a href=\"\\2\">"_s)
            .replace(u"[/url]"_s, u"</a>"_s, Qt::CaseInsensitive);

        rx.setPattern(u"\\[(/)?([bius])\\]"_s);
        description.replace(rx, u"<\\1\\2>"_s);

        rx.setPattern(u"\\[color=(\")?(.+)\\1\\]"_s);
        description.replace(rx, u"<span style=\"color:\\2\">"_s)
            .replace(u"[/color]"_s, u"</span>"_s, Qt::CaseInsensitive);

        rx.setPattern(u"\\[size=(\")?(.+)\\d\\1\\]"_s);
        description.replace(rx, u"<span style=\"font-size:\\2px\">"_s)
            .replace(u"[/size]"_s, u"</span>"_s, Qt::CaseInsensitive);

        html += u"<p style='white-space: pre-wrap;'>" + description + u"</p>";
    }

    // Supplement relative URLs to absolute ones
    const QUrl url {articleLink};
    const QString baseUrl = url.toString(QUrl::RemovePath | QUrl::RemoveQuery);
    convertRelativeUrlToAbsolute(html, baseUrl);

    m_ui->textBrowser->document()->setDefaultStyleSheet(u"p { margin-top: 0; margin-bottom: 12px; } a { color: %1; }"_s
            .arg(Design::color(Design::Token::TextLink).name()));
    m_ui->textBrowser->setHtml(html);

    QTextBlockFormat blockFormat;
    blockFormat.setLineHeight(LINE_HEIGHT_PERCENT, QTextBlockFormat::ProportionalHeight);
    QTextCursor cursor {m_ui->textBrowser->document()};
    cursor.select(QTextCursor::Document);
    cursor.mergeBlockFormat(blockFormat);
}
