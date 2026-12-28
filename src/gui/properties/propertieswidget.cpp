/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022-2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include "propertieswidget.h"

#include <QBoxLayout>
#include <QClipboard>
#include <QDateTime>
#include <QDebug>
#include <QFuture>
#include <QGridLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QUrl>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/types.h"
#include "base/unicodestrings.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "gui/autoexpandabledialog.h"
#include "gui/design/compactrow.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/design/feedback.h"
#include "gui/filterpatternformatmenu.h"
#include "gui/lineedit.h"
#include "gui/trackerlist/trackerlistwidget.h"
#include "gui/transferlistwidget.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "gui/utils/keysequence.h"
#include "downloadedpiecesbar.h"
#include "peerlistwidget.h"
#include "pieceavailabilitybar.h"
#include "proptabbar.h"
#include "speedwidget.h"
#include "ui_propertieswidget.h"

namespace
{
    const int PIECES_BAR_HEIGHT = 10;
    const int LABEL_WIDTH = 140;
    const int ROW_HEIGHT = 20;
    const int ROW_SPACING = 16;
    const int SECTION_SPACING = 24;

    // The lists draw their selection this much wider than the text
    const int LIST_PADDING = 8;
    const QMargins LIST_MARGINS {8, 16, 8, 0};

    class WebSeedDelegate final : public QStyledItemDelegate
    {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;

        void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            Design::paintCompactRowBackground(painter, option);
            Design::paintCompactRow(painter, option, compactRow(index), textRect(option.rect));
            if (option.state.testFlag(QStyle::State_HasFocus))
                option.widget->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &option, painter, option.widget);
        }

        QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            const auto *view = static_cast<const QListWidget *>(option.widget);
            return {0, Design::compactRowHeight(compactRow(index), textRect(view->viewport()->rect()).width())};
        }

    private:
        static QRect textRect(const QRect &rect)
        {
            return rect.adjusted(LIST_PADDING, 0, -LIST_PADDING, 0);
        }

        static Design::CompactRow compactRow(const QModelIndex &index)
        {
            return {.title = index.data().toString(), .isTitleWrapped = true};
        }
    };

    // A hash has no spaces. This lets a line break inside it.
    QString breakableHash(const QString &hash)
    {
        QString result;
        for (qsizetype i = 0; i < hash.size(); i += 4)
            result += hash.sliced(i, qMin<qsizetype>(4, (hash.size() - i))) + QChar(0x200B);
        return result;
    }
}

PropertiesWidget::PropertiesWidget(QWidget *parent)
    : QWidget(parent)
    , m_ui {new Ui::PropertiesWidget}
    , m_storeFilterPatternFormat {u"GUI/PropertiesWidget/FilterPatternFormat"_s}
{
    m_ui->setupUi(this);
    m_ui->verticalLayout->setContentsMargins(0, 0, 0, 0);
    m_ui->verticalLayout->setSpacing(0);

    // Torrent content filtering
    m_contentFilterLine = new LineEdit(this);
    m_contentFilterLine->setPlaceholderText(tr("Filter files..."));
    m_contentFilterLine->setProperty("search", true);
    m_contentFilterLine->setMinimumWidth(80);
    m_contentFilterLine->setFixedHeight(Design::Size::CONTROL);
    m_contentFilterLine->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_contentFilterLine, &QWidget::customContextMenuRequested, this, &PropertiesWidget::showContentFilterContextMenu);
    connect(m_contentFilterLine, &LineEdit::textUpdated, this, &PropertiesWidget::setContentFilterPattern);
    m_ui->contentFilterLayout->insertWidget(0, m_contentFilterLine, 1);
    m_ui->contentFilterLayout->setSpacing(8);
    m_ui->verticalLayout_3->setContentsMargins(LIST_MARGINS);
    m_ui->contentFilterLayout->setContentsMargins(LIST_PADDING, 0, LIST_PADDING, 0);
    m_ui->verticalLayout_3->setSpacing(12);

    m_ui->filesList->setContentDragAllowed(true);
    m_ui->filesList->setDoubleClickAction(TorrentContentWidget::DoubleClickAction::Open);
    m_ui->filesList->setOpenByEnterKey(true);

    // SIGNAL/SLOTS
    auto *contentMenu = new QMenu(this);
    contentMenu->addAction(tr("Select All"), m_ui->filesList, &TorrentContentWidget::checkAll);
    contentMenu->addAction(tr("Select None"), m_ui->filesList, &TorrentContentWidget::checkNone);
    auto *contentMenuButton = new QPushButton(Design::icon(u"more"_s), {}, m_ui->pageContents);
    contentMenuButton->setProperty("kind", u"ghost"_s);
    contentMenuButton->setToolTip(tr("More"));
    contentMenuButton->setAccessibleName(tr("More"));
    connect(contentMenuButton, &QPushButton::clicked, contentMenu, [contentMenu, contentMenuButton]
    {
        contentMenu->popup(contentMenuButton->mapToGlobal(QPoint(0, (contentMenuButton->height() + 4))));
    });
    m_ui->contentFilterLayout->addWidget(contentMenuButton);
    connect(m_ui->listWebSeeds, &QWidget::customContextMenuRequested, this, &PropertiesWidget::displayWebSeedListMenu);
    connect(m_ui->stackedProperties, &QStackedWidget::currentChanged, this, &PropertiesWidget::loadDynamicData);
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::torrentSavePathChanged, this, &PropertiesWidget::updateSavePath);
    connect(m_ui->filesList, &TorrentContentWidget::stateChanged, this, &PropertiesWidget::saveSettings);

    createHeader();
    createGeneralPage();

    // Tracker list
    m_trackerList = new TrackerListWidget(this);
    m_ui->trackerUpButton->setIcon(Design::icon(u"arrow-up"_s));
    m_ui->trackerUpButton->setToolTip(tr("Move up"));
    m_ui->trackerUpButton->setAccessibleName(tr("Move up"));
    m_ui->trackerDownButton->setIcon(Design::icon(u"arrow-down"_s));
    m_ui->trackerDownButton->setToolTip(tr("Move down"));
    m_ui->trackerDownButton->setAccessibleName(tr("Move down"));
    for (QPushButton *button : {m_ui->trackerUpButton, m_ui->trackerDownButton})
    {
        button->setProperty("kind", u"ghost"_s);
        button->setFixedWidth(Design::Size::CONTROL);
    }

    auto *addTrackersButton = new QPushButton(Design::icon(u"plus"_s), TrackerListWidget::tr("Add trackers..."), m_ui->pageTrackers);
    connect(addTrackersButton, &QPushButton::clicked, m_trackerList, &TrackerListWidget::openAddTrackersDialog);
    auto *editTrackersButton = new QPushButton(tr("Edit trackers..."), m_ui->pageTrackers);
    connect(editTrackersButton, &QPushButton::clicked, this, &PropertiesWidget::editTrackersRequested);

    connect(m_ui->trackerUpButton, &QPushButton::clicked, m_trackerList, &TrackerListWidget::decreaseSelectedTrackerTiers);
    connect(m_ui->trackerDownButton, &QPushButton::clicked, m_trackerList, &TrackerListWidget::increaseSelectedTrackerTiers);
    delete m_ui->pageTrackers->layout();
    auto *trackerButtonsLayout = new QHBoxLayout;
    trackerButtonsLayout->setSpacing(8);
    trackerButtonsLayout->addWidget(addTrackersButton);
    trackerButtonsLayout->addWidget(editTrackersButton);
    trackerButtonsLayout->addStretch();
    trackerButtonsLayout->addWidget(m_ui->trackerUpButton);
    trackerButtonsLayout->addWidget(m_ui->trackerDownButton);
    auto *trackersLayout = new QVBoxLayout(m_ui->pageTrackers);
    trackersLayout->setContentsMargins(LIST_MARGINS);
    trackerButtonsLayout->setContentsMargins(LIST_PADDING, 0, LIST_PADDING, 0);
    trackersLayout->setSpacing(12);
    trackersLayout->addLayout(trackerButtonsLayout);
    trackersLayout->addWidget(m_trackerList);
    // Peers list
    m_peerList = new PeerListWidget(this);
    m_addPeersButton = new QPushButton(Design::icon(u"plus"_s), PeerListWidget::tr("Add peers..."), m_ui->pagePeers);
    connect(m_addPeersButton, &QPushButton::clicked, m_peerList, &PeerListWidget::addPeers);
    auto *peerButtonsLayout = new QHBoxLayout;
    peerButtonsLayout->setContentsMargins(LIST_PADDING, 0, LIST_PADDING, 0);
    peerButtonsLayout->addWidget(m_addPeersButton);
    peerButtonsLayout->addStretch();
    m_ui->vBoxLayoutPeerPage->setContentsMargins(LIST_MARGINS);
    m_ui->vBoxLayoutPeerPage->setSpacing(12);
    m_ui->vBoxLayoutPeerPage->addLayout(peerButtonsLayout);
    m_ui->vBoxLayoutPeerPage->addWidget(m_peerList);

    // HTTP sources
    auto *sourcesTitle = new QLabel(tr("HTTP Sources"), m_ui->pageSources);
    sourcesTitle->setFont(Design::font(Design::TextStyle::Section));
    auto *addSourceButton = new QPushButton(Design::icon(u"plus"_s), tr("Add web seed..."), m_ui->pageSources);
    connect(addSourceButton, &QPushButton::clicked, this, &PropertiesWidget::askWebSeed);
    auto *sourceButtonsLayout = new QHBoxLayout;
    sourceButtonsLayout->setContentsMargins(LIST_PADDING, 0, LIST_PADDING, 0);
    sourceButtonsLayout->addWidget(addSourceButton);
    sourceButtonsLayout->addStretch();
    sourcesTitle->setContentsMargins(LIST_PADDING, 0, LIST_PADDING, 0);
    m_ui->verticalLayout_9->setContentsMargins(LIST_MARGINS);
    m_ui->verticalLayout_9->setSpacing(12);
    m_ui->verticalLayout_9->insertWidget(0, sourcesTitle);
    m_ui->verticalLayout_9->insertLayout(1, sourceButtonsLayout);
    m_ui->listWebSeeds->setResizeMode(QListView::Adjust);
    m_ui->listWebSeeds->setItemDelegate(new WebSeedDelegate(m_ui->listWebSeeds));

    for (QAbstractScrollArea *area : std::initializer_list<QAbstractScrollArea *> {m_peerList, m_trackerList, m_ui->filesList, m_ui->listWebSeeds, m_ui->scrollArea})
        area->setFrameShape(QFrame::NoFrame);
    const auto *editWebSeedsHotkey = new QShortcut(Qt::Key_F2, m_ui->listWebSeeds, nullptr, nullptr, Qt::WidgetShortcut);
    connect(editWebSeedsHotkey, &QShortcut::activated, this, &PropertiesWidget::editWebSeed);
    const auto *deleteWebSeedsHotkey = new QShortcut(Utils::KeySequence::deleteItem(), m_ui->listWebSeeds, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteWebSeedsHotkey, &QShortcut::activated, this, &PropertiesWidget::deleteSelectedUrlSeeds);
    connect(m_ui->listWebSeeds, &QListWidget::doubleClicked, this, &PropertiesWidget::editWebSeed);

    configure();
    connect(Preferences::instance(), &Preferences::changed, this, &PropertiesWidget::configure);
}

PropertiesWidget::~PropertiesWidget()
{
    delete m_ui;
}

void PropertiesWidget::showPiecesAvailability(bool show)
{
    m_piecesAvailability->setVisible(show);
    m_ui->labelAverageAvailabilityVal->setVisible(show);
}

void PropertiesWidget::showPiecesDownloaded(bool show)
{
    m_downloadedPieces->setVisible(show);
    m_ui->labelProgressVal->setVisible(show);
}

void PropertiesWidget::createHeader()
{
    m_nameLabel = new QLabel(this);
    m_nameLabel->setTextFormat(Qt::PlainText);
    m_nameLabel->setFont(Design::font(Design::TextStyle::DialogTitle));
    m_nameLabel->setWordWrap(true);
    m_nameLabel->setMinimumWidth(1);

    auto *closeButton = new QPushButton(Design::icon(u"close"_s), {}, this);
    closeButton->setProperty("kind", u"ghost"_s);
    closeButton->setToolTip(tr("Close"));
    closeButton->setAccessibleName(tr("Close"));
    connect(closeButton, &QPushButton::clicked, this, &PropertiesWidget::closeRequested);

    m_startStopButton = new QPushButton(this);
    connect(m_startStopButton, &QPushButton::clicked, this, [this]
    {
        if (!m_torrent)
            return;

        if (m_torrent->isStopped())
            m_torrent->start();
        else
            m_torrent->stop();
    });

    auto *folderButton = new QPushButton(Design::icon(u"folder-open"_s), tr("Open destination folder"), this);
    connect(folderButton, &QPushButton::clicked, this, [this]
    {
        if (m_torrent)
            TransferListWidget::openDestinationFolder(m_torrent);
    });

    auto *moreButton = new QPushButton(Design::icon(u"more"_s), {}, this);
    moreButton->setToolTip(tr("More"));
    moreButton->setAccessibleName(tr("More"));
    connect(moreButton, &QPushButton::clicked, this, [this, moreButton]
    {
        emit moreActionsRequested(moreButton->mapToGlobal(QPoint(0, (moreButton->height() + 4))));
    });

    auto *titleLayout = new QHBoxLayout;
    titleLayout->setSpacing(8);
    titleLayout->addWidget(m_nameLabel, 1);
    titleLayout->addWidget(closeButton, 0, Qt::AlignTop);

    auto *actionsLayout = new QHBoxLayout;
    actionsLayout->setSpacing(8);
    actionsLayout->addWidget(m_startStopButton);
    actionsLayout->addWidget(folderButton);
    actionsLayout->addWidget(moreButton);
    actionsLayout->addStretch();

    auto *header = new QWidget(this);
    m_tabBar = new PropTabBar;
    // The text of the first tab is in line with the name
    m_tabBar->setContentsMargins(-4, 0, 0, 0);

    auto *headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(16, 11, 16, 8);
    headerLayout->setSpacing(12);
    headerLayout->addLayout(titleLayout);
    headerLayout->addLayout(actionsLayout);
    headerLayout->addLayout(m_tabBar);

    auto *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);

    m_ui->verticalLayout->insertWidget(0, header);
    m_ui->verticalLayout->insertWidget(1, line);

    connect(m_tabBar, &PropTabBar::tabChanged, m_ui->stackedProperties, &QStackedWidget::setCurrentIndex);
    connect(m_tabBar, &PropTabBar::tabChanged, this, &PropertiesWidget::saveSettings);
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::torrentsUpdated, this, &PropertiesWidget::updateHeader);
}

void PropertiesWidget::updateHeader()
{
    if (!m_torrent)
    {
        m_nameLabel->clear();
        return;
    }

    const QString name = Utils::Gui::breakableName(m_torrent->name());
    if (m_nameLabel->text() != name)
        m_nameLabel->setText(name);

    const bool isStopped = m_torrent->isStopped();
    const QString text = isStopped ? tr("Start") : tr("Stop");
    if (m_startStopButton->text() != text)
    {
        m_startStopButton->setText(text);
        m_startStopButton->setIcon(Design::icon(isStopped ? u"play"_s : u"stop"_s));
    }
}

void PropertiesWidget::createGeneralPage()
{
    auto *page = m_ui->scrollAreaWidgetContents;
    m_downloadedPieces = new DownloadedPiecesBar(page);
    m_piecesAvailability = new PieceAvailabilityBar(page);
    for (QWidget *bar : std::initializer_list<QWidget *> {m_downloadedPieces, m_piecesAvailability})
    {
        bar->setFixedHeight(PIECES_BAR_HEIGHT);
        bar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    const auto createTitle = [page](const QString &text)
    {
        auto *title = new QLabel(text, page);
        title->setFont(Design::font(Design::TextStyle::Section));
        return title;
    };

    auto *progressSection = new QVBoxLayout;
    progressSection->setSpacing(8);
    auto *progressTitleLayout = new QHBoxLayout;
    progressTitleLayout->addWidget(createTitle(tr("Progress")));
    progressTitleLayout->addStretch();
    progressTitleLayout->addWidget(m_ui->labelProgressVal);
    progressSection->addLayout(progressTitleLayout);
    progressSection->addWidget(m_downloadedPieces);
    progressSection->addWidget(m_piecesAvailability);
    progressSection->addWidget(m_ui->labelAverageAvailabilityVal);
    m_ui->labelAverageAvailabilityVal->setFont(Design::font(Design::TextStyle::Caption));
    m_ui->labelAverageAvailabilityVal->setForegroundRole(QPalette::PlaceholderText);
    progressSection->addStretch();

    using Row = std::pair<QLabel *, QLabel *>;
    const auto createSection = [page, createTitle](const QString &title, const QList<Row> &rows)
    {
        auto *section = new QGridLayout;
        section->setHorizontalSpacing(0);
        section->setVerticalSpacing(ROW_SPACING);
        section->setColumnMinimumWidth(0, LABEL_WIDTH);
        section->setColumnStretch(1, 1);
        section->addWidget(createTitle(title), 0, 0, 1, 2);

        int rowIndex = 1;
        for (const auto &[label, value] : rows)
        {
            QString text = label->text();
            if (text.endsWith(u':'))
                text.chop(1);
            label->setText(text);
            label->setFont(Design::font(Design::TextStyle::Body));
            label->setForegroundRole(QPalette::PlaceholderText);
            label->setWordWrap(true);
            label->setFixedWidth(LABEL_WIDTH);
            label->setMinimumHeight(ROW_HEIGHT);
            label->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
            value->setMinimumHeight(ROW_HEIGHT);
            value->setFont(Design::font(Design::TextStyle::Body));
            value->setWordWrap(true);
            value->setMinimumWidth(1);
            section->addWidget(label, rowIndex, 0, Qt::AlignTop);
            section->addWidget(value, rowIndex, 1, Qt::AlignTop);
            ++rowIndex;
        }
        section->setRowStretch(rowIndex, 1);
        return section;
    };

    auto *transferSection = createSection(tr("Transfer"), {
        {m_ui->labelTimeActive, m_ui->labelElapsedVal}, {m_ui->labelETA, m_ui->labelETAVal}
        , {m_ui->labelDownloaded, m_ui->labelDlTotalVal}, {m_ui->labelUploaded, m_ui->labelUpTotalVal}
        , {m_ui->labelDlSpeed, m_ui->labelDlSpeedVal}, {m_ui->labelUpSpeed, m_ui->labelUpSpeedVal}
        , {m_ui->labelDlLimit, m_ui->labelDlLimitVal}, {m_ui->labelUpLimit, m_ui->labelUpLimitVal}
        , {m_ui->labelConnections, m_ui->labelConnectionsVal}, {m_ui->labelSeeds, m_ui->labelSeedsVal}
        , {m_ui->labelPeers, m_ui->labelPeersVal}, {m_ui->labelRatio, m_ui->labelShareRatioVal}
        , {m_ui->labelPopularity, m_ui->labelPopularityVal}, {m_ui->labelReannounceIn, m_ui->labelReannounceInVal}
        , {m_ui->labelLastSeenComplete, m_ui->labelLastSeenCompleteVal}, {m_ui->labelWasted, m_ui->labelWastedVal}});
    auto *informationSection = createSection(tr("Information"), {
        {m_ui->labelTotalSize, m_ui->labelTotalSizeVal}, {m_ui->labelSavePath, m_ui->labelSavePathVal}
        , {m_ui->labelAddedOn, m_ui->labelAddedOnVal}, {m_ui->labelCompletedOn, m_ui->labelCompletedOnVal}
        , {m_ui->labelTotalPieces, m_ui->labelTotalPiecesVal}, {m_ui->labelPrivate, m_ui->labelPrivateVal}
        , {m_ui->labelCreatedBy, m_ui->labelCreatedByVal}, {m_ui->labelCreatedOn, m_ui->labelCreatedOnVal}
        , {m_ui->labelInfohash1, m_ui->labelInfohash1Val}, {m_ui->labelInfohash2, m_ui->labelInfohash2Val}
        , {m_ui->labelComment, m_ui->labelCommentVal}});

    // The hashes are long, so copying them is easier than selecting them
    const auto addCopyButton = [this, page, informationSection](QWidget *value, const QString &toolTip, const auto &getText)
    {
        int row = 0;
        int column = 0;
        int rowSpan = 0;
        int columnSpan = 0;
        informationSection->getItemPosition(informationSection->indexOf(value), &row, &column, &rowSpan, &columnSpan);
        auto *button = new QPushButton(Design::icon(u"copy"_s, Design::Token::TextSecondary), {}, page);
        button->setProperty("kind", u"ghost"_s);
        button->setToolTip(toolTip);
        button->setAccessibleName(toolTip);
        informationSection->addWidget(button, row, 2, Qt::AlignTop);
        connect(button, &QPushButton::clicked, this, [this, getText]
        {
            if (m_torrent)
                QGuiApplication::clipboard()->setText(getText(m_torrent->infoHash()));
        });
    };
    addCopyButton(m_ui->labelInfohash1Val, tr("Copy info hash v1"), [](const BitTorrent::InfoHash &hash) { return hash.v1().toString(); });
    addCopyButton(m_ui->labelInfohash2Val, tr("Copy info hash v2"), [](const BitTorrent::InfoHash &hash) { return hash.v2().toString(); });
    for (QLabel *label : {m_ui->labelInfohash1Val, m_ui->labelInfohash2Val})
        label->setTextInteractionFlags(Qt::NoTextInteraction);

    m_ui->labelSavePathVal->setTextFormat(Qt::RichText);
    m_ui->labelSavePathVal->setOpenExternalLinks(false);
    m_ui->labelSavePathVal->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    m_ui->labelSavePathVal->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_ui->labelSavePathVal, &QLabel::linkActivated, this, [this]
    {
        if (m_torrent)
            TransferListWidget::openDestinationFolder(m_torrent);
    });
    connect(m_ui->labelSavePathVal, &QWidget::customContextMenuRequested, this, [this]
    {
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addAction(Design::icon(u"copy"_s), tr("Copy save path"), this, [this]
        {
            if (m_torrent)
                QGuiApplication::clipboard()->setText(m_torrent->savePath().toString());
        });
        menu->popup(QCursor::pos());
    });

    m_sectionsLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_sectionsLayout->setSpacing(SECTION_SPACING);
    m_sectionsLayout->addLayout(progressSection, 1);
    m_sectionsLayout->addLayout(transferSection, 1);
    m_sectionsLayout->addLayout(informationSection, 1);

    delete page->layout();
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(16, 16, 16, 16);
    pageLayout->setSpacing(16);
    pageLayout->addWidget(createProblemBanner(page));
    pageLayout->addLayout(m_sectionsLayout);
    pageLayout->addStretch();

    // The labels have moved to the new layout, so the old boxes are empty now
    delete m_ui->groupBar;
    delete m_ui->lineBelowBars;
    delete m_ui->groupTransferBox;
    delete m_ui->groupInfosBox;

    m_ui->pageGeneral->layout()->setContentsMargins(0, 0, 0, 0);
    m_ui->scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    page->setAutoFillBackground(false);
    m_ui->scrollArea->viewport()->setAutoFillBackground(false);
}

QWidget *PropertiesWidget::createProblemBanner(QWidget *parent)
{
    m_problemBanner = new Banner(Banner::Type::Error, parent);
    m_problemBanner->hide();

    // A start clears the error
    m_tryAgainButton = m_problemBanner->addButton(tr("Try again"));
    connect(m_tryAgainButton, &QPushButton::clicked, this, [this]
    {
        if (m_torrent)
            m_torrent->start();
    });
    connect(m_problemBanner->addButton(tr("Set location...")), &QPushButton::clicked, this, &PropertiesWidget::setLocationRequested);
    // There are no files that a recheck could harm, so there is no question
    m_recheckButton = m_problemBanner->addButton(tr("Force recheck"));
    connect(m_recheckButton, &QPushButton::clicked, this, [this]
    {
        if (m_torrent)
            m_torrent->forceRecheck();
    });

    return m_problemBanner;
}

void PropertiesWidget::updateProblemBanner()
{
    const bool isMissingFiles = (m_torrent->state() == BitTorrent::TorrentState::MissingFiles);
    const bool isErrored = (m_torrent->state() == BitTorrent::TorrentState::Error);
    if (isMissingFiles)
        m_problemBanner->setText(tr("The files are not in %1.").arg(Utils::Gui::breakableName(m_torrent->actualStorageLocation().toString())));
    else if (isErrored)
        m_problemBanner->setText(tr("Errored: %1", "%1 is the reason").arg(m_torrent->error()));
    m_tryAgainButton->setVisible(isErrored);
    m_recheckButton->setVisible(isMissingFiles);
    m_problemBanner->setVisible(isMissingFiles || isErrored);
}

void PropertiesWidget::setWide(const bool wide)
{
    m_isWide = wide;
    m_problemBanner->setNarrow(!wide);
    m_sectionsLayout->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);

    // There is room for a table only at the bottom of the window
    m_ui->filesList->setCompact(!wide);
    m_trackerList->setCompact(!wide);
    m_peerList->setCompact(!wide);
    if (auto *speedWidget = qobject_cast<SpeedWidget *>(m_speedWidget))
        speedWidget->setWide(wide);
}

void PropertiesWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // Nothing was updated while the panel was hidden
    loadDynamicData();
}

void PropertiesWidget::clear()
{
    qDebug("Clearing torrent properties");
    m_ui->labelSavePathVal->clear();
    m_ui->labelCreatedOnVal->clear();
    m_ui->labelTotalPiecesVal->clear();
    m_ui->labelPrivateVal->clear();
    m_ui->labelInfohash1Val->clear();
    m_ui->labelInfohash2Val->clear();
    m_ui->labelCommentVal->clear();
    m_ui->labelProgressVal->clear();
    m_ui->labelAverageAvailabilityVal->clear();
    m_ui->labelWastedVal->clear();
    m_ui->labelUpTotalVal->clear();
    m_ui->labelDlTotalVal->clear();
    m_ui->labelUpLimitVal->clear();
    m_ui->labelDlLimitVal->clear();
    m_ui->labelElapsedVal->clear();
    m_ui->labelConnectionsVal->clear();
    m_ui->labelReannounceInVal->clear();
    m_ui->labelShareRatioVal->clear();
    m_ui->labelPopularityVal->clear();
    m_ui->listWebSeeds->clear();
    m_ui->labelETAVal->clear();
    m_ui->labelSeedsVal->clear();
    m_ui->labelPeersVal->clear();
    m_ui->labelDlSpeedVal->clear();
    m_ui->labelUpSpeedVal->clear();
    m_ui->labelTotalSizeVal->clear();
    m_ui->labelCompletedOnVal->clear();
    m_ui->labelLastSeenCompleteVal->clear();
    m_ui->labelCreatedByVal->clear();
    m_ui->labelAddedOnVal->clear();
    m_downloadedPieces->clear();
    m_piecesAvailability->clear();
    m_peerList->clear();
    m_contentFilterLine->clear();
}

BitTorrent::Torrent *PropertiesWidget::getCurrentTorrent() const
{
    return m_torrent;
}

TrackerListWidget *PropertiesWidget::getTrackerList() const
{
    return m_trackerList;
}

PeerListWidget *PropertiesWidget::getPeerList() const
{
    return m_peerList;
}

QTreeView *PropertiesWidget::getFilesList() const
{
    return m_ui->filesList;
}

PropTabBar *PropertiesWidget::tabBar() const
{
    return m_tabBar;
}

LineEdit *PropertiesWidget::contentFilterLine() const
{
    return m_contentFilterLine;
}

void PropertiesWidget::updateSavePath(BitTorrent::Torrent *const torrent)
{
    if (torrent == m_torrent)
    {
        const QString path = m_torrent->savePath().toString();
        m_ui->labelSavePathVal->setToolTip(path);
        // A line can break after each folder
        const QString text = path.toHtmlEscaped().replace(u'/', u"/&#8203;"_s).replace(u'\\', u"\\&#8203;"_s);
        m_ui->labelSavePathVal->setText(u"<a href=\"folder\" style=\"text-decoration: none\">%1</a>"_s.arg(text));
    }
}

void PropertiesWidget::showContentFilterContextMenu()
{
    QMenu *menu = m_contentFilterLine->createStandardContextMenu();

    auto *formatMenu = new FilterPatternFormatMenu(m_storeFilterPatternFormat.get(FilterPatternFormat::Wildcards), menu);
    connect(formatMenu, &FilterPatternFormatMenu::patternFormatChanged, this, [this](const FilterPatternFormat format)
    {
        m_storeFilterPatternFormat = format;
        setContentFilterPattern();
    });

    menu->addSeparator();
    menu->addMenu(formatMenu);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(QCursor::pos());
}

void PropertiesWidget::setContentFilterPattern()
{
    m_ui->filesList->setFilterPattern(m_contentFilterLine->text(), m_storeFilterPatternFormat.get(FilterPatternFormat::Wildcards));
}

void PropertiesWidget::loadTorrentInfos(BitTorrent::Torrent *const torrent)
{
    clear();
    m_torrent = torrent;
    m_downloadedPieces->setTorrent(m_torrent);
    m_piecesAvailability->setTorrent(m_torrent);
    m_trackerList->setTorrent(m_torrent);
    m_ui->filesList->setContentHandler(m_torrent);
    updateHeader();
    if (!m_torrent)
        return;

    // Save path
    updateSavePath(m_torrent);
    // Info hashes
    m_ui->labelInfohash1Val->setText(m_torrent->infoHash().v1().isValid() ? breakableHash(m_torrent->infoHash().v1().toString()) : tr("N/A"));
    m_ui->labelInfohash2Val->setText(m_torrent->infoHash().v2().isValid() ? breakableHash(m_torrent->infoHash().v2().toString()) : tr("N/A"));
    // URL seeds
    loadUrlSeeds();
    if (m_torrent->hasMetadata())
    {
        // Creation date
        m_ui->labelCreatedOnVal->setText(QLocale().toString(m_torrent->creationDate(), QLocale::ShortFormat));

        m_ui->labelTotalSizeVal->setText(Utils::Misc::friendlyUnit(m_torrent->totalSize()));

        // Comment
        m_ui->labelCommentVal->setText(Utils::Misc::parseHtmlLinks(m_torrent->comment().toHtmlEscaped()));

        m_ui->labelCreatedByVal->setText(m_torrent->creator());

        m_ui->labelPrivateVal->setText(m_torrent->isPrivate() ? tr("Yes") : tr("No"));
    }
    else
    {
        m_ui->labelPrivateVal->setText(tr("N/A"));
    }

    // Load dynamic data
    loadDynamicData();
}

void PropertiesWidget::readSettings()
{
    const Preferences *const pref = Preferences::instance();
    m_ui->filesList->restoreTableState(pref->getPropFileListState());
    m_tabBar->setCurrentIndex(pref->getPropCurTab());
}

void PropertiesWidget::saveSettings()
{
    Preferences *const pref = Preferences::instance();
    pref->setPropFileListState(m_ui->filesList->tableState());
    // Remember current tab
    pref->setPropCurTab(m_tabBar->currentIndex());
}

void PropertiesWidget::reloadPreferences()
{
    // Take program preferences into consideration
    m_peerList->updatePeerHostNameResolutionState();
    m_peerList->updatePeerCountryResolutionState();
}

void PropertiesWidget::loadDynamicData()
{
    // Refresh only if the torrent handle is valid and visible
    if (!m_torrent || !isVisible()) return;

    // Transfer infos
    switch (m_ui->stackedProperties->currentIndex())
    {
    case PropTabBar::MainTab:
        {
            updateProblemBanner();

            m_ui->labelWastedVal->setText(Utils::Misc::friendlyUnit(m_torrent->wastedSize()));

            m_ui->labelUpTotalVal->setText(tr("%1 (%2 this session)").arg(Utils::Misc::friendlyUnit(m_torrent->totalUpload())
                , Utils::Misc::friendlyUnit(m_torrent->totalPayloadUpload())));

            m_ui->labelDlTotalVal->setText(tr("%1 (%2 this session)").arg(Utils::Misc::friendlyUnit(m_torrent->totalDownload())
                , Utils::Misc::friendlyUnit(m_torrent->totalPayloadDownload())));

            m_ui->labelUpLimitVal->setText(m_torrent->uploadLimit() <= 0 ? C_INFINITY : Utils::Misc::friendlyUnit(m_torrent->uploadLimit(), true));

            m_ui->labelDlLimitVal->setText(m_torrent->downloadLimit() <= 0 ? C_INFINITY : Utils::Misc::friendlyUnit(m_torrent->downloadLimit(), true));

            QString elapsedString;
            if (m_torrent->isFinished())
            {
                elapsedString = tr("%1 (seeded for %2)", "e.g. 4m39s (seeded for 3m10s)")
                        .arg(Utils::Misc::userFriendlyDuration(m_torrent->activeTime())
                                , Utils::Misc::userFriendlyDuration(m_torrent->finishedTime()));
            }
            else
            {
                elapsedString = Utils::Misc::userFriendlyDuration(m_torrent->activeTime());
            }
            m_ui->labelElapsedVal->setText(elapsedString);

            m_ui->labelConnectionsVal->setText(tr("%1 (%2 max)", "%1 and %2 are numbers, e.g. 3 (10 max)")
                                           .arg(m_torrent->connectionsCount())
                                           .arg(m_torrent->connectionsLimit() < 0 ? C_INFINITY : QString::number(m_torrent->connectionsLimit())));

            m_ui->labelETAVal->setText(Utils::Misc::userFriendlyDuration(m_torrent->eta(), MAX_ETA, Utils::Misc::TimeResolution::Seconds));

            // Update next announce time
            m_ui->labelReannounceInVal->setText(Utils::Misc::userFriendlyDuration(m_torrent->nextAnnounce()));

            // Update ratio info
            const qreal ratio = m_torrent->realRatio();
            m_ui->labelShareRatioVal->setText(ratio >= BitTorrent::Torrent::MAX_RATIO ? C_INFINITY : Utils::String::fromDouble(ratio, 2));

            const qreal popularity = m_torrent->popularity();
            m_ui->labelPopularityVal->setText(popularity >= BitTorrent::Torrent::MAX_RATIO ? C_INFINITY : Utils::String::fromDouble(popularity, 2));

            m_ui->labelSeedsVal->setText(tr("%1 (%2 total)", "%1 and %2 are numbers, e.g. 3 (10 total)")
                .arg(QString::number(m_torrent->seedsCount())
                    , QString::number(m_torrent->totalSeedsCount())));

            m_ui->labelPeersVal->setText(tr("%1 (%2 total)", "%1 and %2 are numbers, e.g. 3 (10 total)")
                .arg(QString::number(m_torrent->leechsCount())
                    , QString::number(m_torrent->totalLeechersCount())));

            const qlonglong dlDuration = m_torrent->activeTime() - m_torrent->finishedTime();
            const QString dlAvg = Utils::Misc::friendlyUnit((m_torrent->totalDownload() / ((dlDuration == 0) ? -1 : dlDuration)), true);
            m_ui->labelDlSpeedVal->setText(tr("%1 (%2 avg.)", "%1 and %2 are speed rates, e.g. 200KiB/s (100KiB/s avg.)")
                .arg(Utils::Misc::friendlyUnit(m_torrent->downloadPayloadRate(), true), dlAvg));

            const qlonglong ulDuration = m_torrent->activeTime();
            const QString ulAvg = Utils::Misc::friendlyUnit((m_torrent->totalUpload() / ((ulDuration == 0) ? -1 : ulDuration)), true);
            m_ui->labelUpSpeedVal->setText(tr("%1 (%2 avg.)", "%1 and %2 are speed rates, e.g. 200KiB/s (100KiB/s avg.)")
                .arg(Utils::Misc::friendlyUnit(m_torrent->uploadPayloadRate(), true), ulAvg));

            m_ui->labelLastSeenCompleteVal->setText(m_torrent->lastSeenComplete().isValid() ? QLocale().toString(m_torrent->lastSeenComplete(), QLocale::ShortFormat) : tr("Never"));

            m_ui->labelCompletedOnVal->setText(m_torrent->completedTime().isValid() ? QLocale().toString(m_torrent->completedTime(), QLocale::ShortFormat) : QString {});

            m_ui->labelAddedOnVal->setText(QLocale().toString(m_torrent->addedTime(), QLocale::ShortFormat));

            if (m_torrent->hasMetadata())
            {
                m_ui->labelTotalPiecesVal->setText(tr("%1 x %2 (have %3)", "(torrent pieces) eg 152 x 4MB (have 25)").arg(m_torrent->piecesCount()).arg(Utils::Misc::friendlyUnit(m_torrent->pieceLength())).arg(m_torrent->piecesHave()));

                if (!m_torrent->isFinished() && !m_torrent->isStopped() && !m_torrent->isQueued() && !m_torrent->isChecking())
                {
                    // Pieces availability
                    showPiecesAvailability(true);

                    m_torrent->fetchPieceAvailability().then(this
                            , [this, torrent = QPointer(m_torrent)](const QList<int> &pieceAvailability)
                    {
                        if (m_torrent && (m_torrent == torrent))
                            m_piecesAvailability->setAvailability(pieceAvailability);
                    });

                    m_ui->labelAverageAvailabilityVal->setText(tr("Availability: %1").arg(Utils::String::fromDouble(m_torrent->distributedCopies(), 3)));
                }
                else
                {
                    showPiecesAvailability(false);
                }

                // Progress
                qreal progress = m_torrent->progress() * 100.;
                m_ui->labelProgressVal->setText(tr("%1 of %2", "e.g. 64% of 2.10 GiB")
                    .arg((Utils::String::fromDouble(progress, 1) + u'%'), Utils::Misc::friendlyUnit(m_torrent->wantedSize())));

                m_torrent->fetchDownloadingPieces().then(this
                        , [this, torrent = QPointer(m_torrent)](const QBitArray &downloadingPieces)
                {
                    if (m_torrent && (m_torrent == torrent))
                        m_downloadedPieces->setProgress(m_torrent->pieces(), downloadingPieces);
                });
            }
            else
            {
                showPiecesAvailability(false);
            }
        }
        break;
    case PropTabBar::PeersTab:
    {
        const QString obstacle = m_peerList->addPeersObstacle();
        m_addPeersButton->setEnabled(obstacle.isEmpty());
        m_addPeersButton->setToolTip(obstacle);
    }
        // Load peers
        m_peerList->loadPeers(m_torrent);
        break;
    case PropTabBar::FilesTab:
        m_ui->filesList->refresh();
        break;
    default:;
    }
}

void PropertiesWidget::loadUrlSeeds()
{
    if (!m_torrent)
        return;

    m_torrent->fetchURLSeeds().then(this, [this, torrent = QPointer(m_torrent)](const QList<QUrl> &urlSeeds)
    {
        if (!m_torrent || (m_torrent != torrent))
            return;

        m_ui->listWebSeeds->clear();
        qDebug("Loading web seeds");
        // Add url seeds
        for (const QUrl &urlSeed : urlSeeds)
        {
            qDebug("Loading web seed: %s", qUtf8Printable(urlSeed.toString()));
            new QListWidgetItem(urlSeed.toString(), m_ui->listWebSeeds);
        }
    });
}

void PropertiesWidget::displayWebSeedListMenu()
{
    if (!m_torrent) return;

    const QModelIndexList rows = m_ui->listWebSeeds->selectionModel()->selectedRows();

    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("Add web seed..."), this, &PropertiesWidget::askWebSeed);

    if (!rows.isEmpty())
    {
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Remove web seed")
            , this, &PropertiesWidget::deleteSelectedUrlSeeds);
        menu->addSeparator();
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("Copy web seed URL")
            , this, &PropertiesWidget::copySelectedWebSeedsToClipboard);
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Edit web seed URL...")
            , this, &PropertiesWidget::editWebSeed);
    }

    menu->popup(QCursor::pos());
}

void PropertiesWidget::configure()
{
    const auto *preferences = Preferences::instance();

    // Torrent Content Widget
    m_ui->filesList->setContentDragEnabled(preferences->isTorrentContentDragEnabled());

    // Speed widget
    if (preferences->isSpeedWidgetEnabled())
    {
        if (!qobject_cast<SpeedWidget *>(m_speedWidget))
        {
            if (m_speedWidget)
            {
                m_ui->speedLayout->removeWidget(m_speedWidget);
                delete m_speedWidget;
            }

            auto *speedWidget = new SpeedWidget(this);
            speedWidget->setWide(m_isWide);
            m_speedWidget = speedWidget;
            m_ui->speedLayout->addWidget(m_speedWidget);
        }
    }
    else
    {
        if (!qobject_cast<QLabel *>(m_speedWidget))
        {
            if (m_speedWidget)
            {
                m_ui->speedLayout->removeWidget(m_speedWidget);
                delete m_speedWidget;
            }

            const auto displayText = u"<center><b>%1</b><p><a href=\"#\">%2</a></p></center>"_s
                .arg(tr("Speed graphs are disabled"), tr("You can enable it in Advanced Options"));
            auto *label = new QLabel(displayText, this);
            label->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
            connect(label, &QLabel::linkActivated, this, &PropertiesWidget::openAdvancedSettingsLinkActivated);
            m_speedWidget = label;
            m_ui->speedLayout->addWidget(m_speedWidget);
        }
    }
}

void PropertiesWidget::askWebSeed()
{
    // Ask user for a new url seed
    const std::optional<QString> urlSeed = AutoExpandableDialog::getValidText(this, tr("Add web seed", "Add HTTP source")
            , tr("Add web seed:"), u"http://www."_s, [this](const QString &text) { return checkWebSeed(text); }, Qt::ImhUrlCharactersOnly);
    if (!urlSeed)
        return;

    if (m_torrent)
        m_torrent->addUrlSeeds({*urlSeed});
    // Refresh the seeds list
    loadUrlSeeds();
}

QString PropertiesWidget::checkWebSeed(const QString &url) const
{
    if (!m_ui->listWebSeeds->findItems(url, Qt::MatchFixedString).empty())
        return tr("This web seed is already in the list.");
    return {};
}

void PropertiesWidget::deleteSelectedUrlSeeds()
{
    const QList<QListWidgetItem *> selectedItems = m_ui->listWebSeeds->selectedItems();
    if (selectedItems.isEmpty()) return;

    QList<QUrl> urlSeeds;
    urlSeeds.reserve(selectedItems.size());

    for (const QListWidgetItem *item : selectedItems)
        urlSeeds << item->text();

    m_torrent->removeUrlSeeds(urlSeeds);
    // Refresh list
    loadUrlSeeds();

    const QString text = (urlSeeds.size() == 1) ? Toast::removedText(urlSeeds.first().toString())
            : tr("Removed %1 web seeds.").arg(urlSeeds.size());
    Toast::showRemoved(this, text, [this, id = m_torrent->id(), urlSeeds]
    {
        if (BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
        {
            torrent->addUrlSeeds(urlSeeds);
            if (torrent == m_torrent)
                loadUrlSeeds();
        }
    });
}

void PropertiesWidget::copySelectedWebSeedsToClipboard() const
{
    const QList<QListWidgetItem *> selectedItems = m_ui->listWebSeeds->selectedItems();
    if (selectedItems.isEmpty()) return;

    QStringList urlsToCopy;
    for (const QListWidgetItem *item : selectedItems)
        urlsToCopy << item->text();

    QApplication::clipboard()->setText(urlsToCopy.join(u'\n'));
}

void PropertiesWidget::editWebSeed()
{
    const QList<QListWidgetItem *> selectedItems = m_ui->listWebSeeds->selectedItems();
    if (selectedItems.size() != 1) return;

    const QString oldSeed = selectedItems.last()->text();
    const std::optional<QString> newSeed = AutoExpandableDialog::getValidText(this, tr("Web seed editing"), tr("Web seed URL:"), oldSeed
            , [this, &oldSeed](const QString &text) { return (text == oldSeed) ? QString() : checkWebSeed(text); }, Qt::ImhUrlCharactersOnly);
    if (!newSeed || (*newSeed == oldSeed) || !m_torrent)
        return;

    m_torrent->removeUrlSeeds({oldSeed});
    m_torrent->addUrlSeeds({*newSeed});
    loadUrlSeeds();
}
