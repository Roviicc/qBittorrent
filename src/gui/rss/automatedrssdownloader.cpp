/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2017, 2023  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2010  Christophe Dumez <chris@qbittorrent.org>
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

#include "automatedrssdownloader.h"

#include <limits>

#include <QAction>
#include <QCursor>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QShortcut>
#include <QSignalBlocker>
#include <QString>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/path.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_feed.h"
#include "base/rss/rss_folder.h"
#include "base/rss/rss_session.h"
#include "base/utils/compare.h"
#include "base/utils/io.h"
#include "base/utils/string.h"
#include "gui/addtorrentparamswidget.h"
#include "gui/autoexpandabledialog.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "gui/design/emptystate.h"
#include "gui/design/feedback.h"
#include "gui/design/pageactions.h"
#include "gui/torrentcategorydialog.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "gui/utils/keysequence.h"
#include "ui_automatedrssdownloader.h"

const QString EXT_JSON = u".json"_s;
const QString EXT_LEGACY = u".rssrules"_s;

namespace
{
    const int NARROW_PAGE_WIDTH = 860;
    const int NARROW_FORM_WIDTH = 420;
    const int NARROW_MATCHES_HEIGHT = 200;
    const int RULES_WIDTH = 240;
    const int RULES_WIDTH_NARROW = 180;
    const int MATCHES_WIDTH = 320;
    const int BANNER_MARGIN = 16;

    QString checkRuleName(const QString &name)
    {
        if (RSS::AutoDownloader::instance()->hasRule(name.trimmed()))
            return AutomatedRssDownloader::tr("A rule with this name already exists, please choose another name.");
        return {};
    }
}

AutomatedRssDownloader::AutomatedRssDownloader(QWidget *parent)
    : QWidget(parent)
    , m_formatFilterJSON {u"%1 (*%2)"_s.arg(tr("Rules"), EXT_JSON)}
    , m_formatFilterLegacy {u"%1 (*%2)"_s.arg(tr("Rules (legacy)"), EXT_LEGACY)}
    , m_ui {new Ui::AutomatedRssDownloader}
    , m_addTorrentParamsWidget {new AddTorrentParamsWidget}
    , m_headerActions {new PageActions}
    , m_storeMainSplitterState {u"GUI/Qt6/RSSFeedDownloader/HSplitterSizes"_s}
{
    m_ui->setupUi(this);

    m_ui->paramsLayout->addWidget(m_addTorrentParamsWidget);
    m_ui->labelRuleName->setFont(Design::font(Design::TextStyle::DialogTitle));
    m_ui->ruleMenuButton->setIcon(Design::icon(u"more"_s, Design::Token::TextPrimary));
    m_ui->ruleMenuButton->setFixedWidth(Design::Size::CONTROL);
    connect(m_ui->ruleMenuButton, &QAbstractButton::clicked, this, &AutomatedRssDownloader::displayRulesListMenu);

    // An error below one field must not move the other field
    for (int i = 0; i < m_ui->containsLayout->count(); ++i)
        m_ui->containsLayout->itemAt(i)->setAlignment(Qt::AlignTop);
    m_ui->containsError->setField(m_ui->lineContains);
    m_ui->notContainsError->setField(m_ui->lineNotContains);
    m_ui->episodeError->setField(m_ui->lineEFilter);

    m_ui->prioritySpinBox->setMinimum(std::numeric_limits<int>::min());
    m_ui->prioritySpinBox->setMaximum(std::numeric_limits<int>::max());
    // Room for every number would make the field much too wide
    m_ui->prioritySpinBox->setMinimumWidth(72);
    m_ui->prioritySpinBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    // Header
    const auto addAction = [this](const QString &text, const QString &iconName, const QString &kind, const auto &slot)
    {
        auto *action = new QAction(text, this);
        // The text of a button would lose its dots
        action->setIconText(QString(text).remove(u'&'));
        connect(action, &QAction::triggered, this, slot);
        m_headerActions->addActionButton(action, iconName, kind);
    };
    addAction(tr("&Import..."), {}, u"ghost"_s, &AutomatedRssDownloader::onImportBtnClicked);
    addAction(tr("&Export..."), {}, u"ghost"_s, &AutomatedRssDownloader::onExportBtnClicked);
    addAction(tr("Add new rule..."), u"plus"_s, {}, &AutomatedRssDownloader::onAddRuleBtnClicked);
    m_headerActions->hide();

    m_disabledBanner = new Banner(Banner::Type::Info);
    m_disabledBanner->setText(tr("Auto downloading of RSS torrents is currently disabled. You can enable it in application settings."));
    connect(m_disabledBanner->addButton(tr("Enable auto downloading of RSS torrents")), &QAbstractButton::clicked, this, []
    {
        RSS::AutoDownloader::instance()->setProcessingEnabled(true);
    });
    m_ui->bannerLayout->addWidget(m_disabledBanner);

    m_noRulesState = new EmptyState(u"sliders"_s);
    m_noRulesState->setTitle(tr("No download rules yet"));
    m_noRulesState->setText(tr("A rule downloads the torrents of new articles that match it."));
    connect(m_noRulesState->addButton(u"plus"_s, tr("Add new rule..."), true), &QAbstractButton::clicked, this, &AutomatedRssDownloader::onAddRuleBtnClicked);
    m_ui->ruleStack->addWidget(m_noRulesState);

    // Ui Settings
    m_ui->ruleList->setSortingEnabled(true);
    m_ui->ruleList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_ui->matchingArticlesTree->setSortingEnabled(true);
    m_ui->matchingArticlesTree->sortByColumn(0, Qt::AscendingOrder);
    m_ui->mainSplitter->setStretchFactor(1, 1);
    m_ui->ruleList->setTextElideMode(Qt::ElideRight);
    m_ui->matchingArticlesTree->setTextElideMode(Qt::ElideRight);

    // Every change in the form is part of the rule at once, so the matching articles are always right
    m_ui->ruleScrollArea->viewport()->installEventFilter(this);

    connect(m_ui->checkRegex, &QAbstractButton::toggled, this, &AutomatedRssDownloader::updateFieldsToolTips);
    connect(m_ui->ruleList, &QWidget::customContextMenuRequested, this, &AutomatedRssDownloader::displayRulesListMenu);

    m_episodeRegex = new QRegularExpression(u"^(^\\d{1,4}x(\\d{1,4}(-(\\d{1,4})?)?;){1,}){1,1}"_s
                                            , QRegularExpression::CaseInsensitiveOption);
    const QString tip = u"<p>" + tr("Matches articles based on episode filter.") + u"</p><p><b>" + tr("Example: ")
        + u"1x2;8-15;5;30-;</b>" + tr(" will match 2, 5, 8 through 15, 30 and onward episodes of season one", "example X will match") + u"</p>"
        + u"<p>" + tr("Episode filter rules: ") + u"</p><ul><li>" + tr("Season number is a mandatory non-zero value") + u"</li>"
        + u"<li>" + tr("Episode number is a mandatory positive value") + u"</li>"
        + u"<li>" + tr("Filter must end with semicolon") + u"</li>"
        + u"<li>" + tr("Three range types for episodes are supported: ") + u"</li>" + u"<li><ul>"
        + u"<li>" + tr("Single number: <b>1x25;</b> matches episode 25 of season one") + u"</li>"
        + u"<li>" + tr("Normal range: <b>1x25-40;</b> matches episodes 25 through 40 of season one") + u"</li>"
        + u"<li>" + tr("Infinite range: <b>1x25-;</b> matches episodes 25 and upward of season one, and all episodes of later seasons") + u"</li>" + u"</ul></li></ul>";
    m_ui->lineEFilter->setToolTip(tip);

    const QByteArray splitterState = m_storeMainSplitterState;
    m_isSplitterMoved = !splitterState.isEmpty() && m_ui->mainSplitter->restoreState(splitterState);
    connect(m_ui->mainSplitter, &QSplitter::splitterMoved, this, [this] { m_isSplitterMoved = true; });

    connect(RSS::AutoDownloader::instance(), &RSS::AutoDownloader::ruleAdded, this, &AutomatedRssDownloader::handleRuleAdded);
    connect(RSS::AutoDownloader::instance(), &RSS::AutoDownloader::ruleRenamed, this, &AutomatedRssDownloader::handleRuleRenamed);
    connect(RSS::AutoDownloader::instance(), &RSS::AutoDownloader::ruleChanged, this, &AutomatedRssDownloader::handleRuleChanged);
    connect(RSS::AutoDownloader::instance(), &RSS::AutoDownloader::ruleAboutToBeRemoved, this, &AutomatedRssDownloader::handleRuleAboutToBeRemoved);

    // Update matching articles when necessary
    connect(m_ui->lineContains, &QLineEdit::textEdited, this, &AutomatedRssDownloader::handleRuleDefinitionChanged);
    connect(m_ui->lineContains, &QLineEdit::textEdited, this, &AutomatedRssDownloader::updateMustLineValidity);
    connect(m_ui->lineNotContains, &QLineEdit::textEdited, this, &AutomatedRssDownloader::handleRuleDefinitionChanged);
    connect(m_ui->lineNotContains, &QLineEdit::textEdited, this, &AutomatedRssDownloader::updateMustNotLineValidity);
    connect(m_ui->lineEFilter, &QLineEdit::textEdited, this, &AutomatedRssDownloader::handleRuleDefinitionChanged);
    connect(m_ui->lineEFilter, &QLineEdit::textEdited, this, &AutomatedRssDownloader::updateEpisodeFilterValidity);
    connect(m_ui->checkRegex, &QCheckBox::checkStateChanged, this, &AutomatedRssDownloader::handleRuleDefinitionChanged);
    connect(m_ui->checkRegex, &QCheckBox::checkStateChanged, this, &AutomatedRssDownloader::updateMustLineValidity);
    connect(m_ui->checkRegex, &QCheckBox::checkStateChanged, this, &AutomatedRssDownloader::updateMustNotLineValidity);
    connect(m_ui->checkSmart, &QCheckBox::checkStateChanged, this, &AutomatedRssDownloader::handleRuleDefinitionChanged);
    connect(m_ui->spinIgnorePeriod, &QSpinBox::valueChanged, this, &AutomatedRssDownloader::handleRuleDefinitionChanged);

    connect(m_ui->listFeeds, &QListWidget::itemChanged, this, &AutomatedRssDownloader::handleFeedCheckStateChange);

    connect(m_ui->ruleList, &QListWidget::itemSelectionChanged, this, &AutomatedRssDownloader::updateRuleDefinitionBox);
    connect(m_ui->ruleList, &QListWidget::itemChanged, this, &AutomatedRssDownloader::handleRuleCheckStateChange);

    const auto *editHotkey = new QShortcut(Qt::Key_F2, m_ui->ruleList, nullptr, nullptr, Qt::WidgetShortcut);
    connect(editHotkey, &QShortcut::activated, this, &AutomatedRssDownloader::renameSelectedRule);
    const auto *deleteHotkey = new QShortcut(Utils::KeySequence::deleteItem(), m_ui->ruleList, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, &AutomatedRssDownloader::onRemoveRuleBtnClicked);

    connect(m_ui->ruleList, &QAbstractItemView::doubleClicked, this, &AutomatedRssDownloader::renameSelectedRule);

    loadFeedList();

    m_ui->ruleList->blockSignals(true);
    for (const RSS::AutoDownloadRule &rule : asConst(RSS::AutoDownloader::instance()->rules()))
        createRuleItem(rule);
    m_ui->ruleList->blockSignals(false);

    if (m_ui->ruleList->count() > 0)
        m_ui->ruleList->setCurrentRow(0);
    updateRuleDefinitionBox();
    updateRuleState();
    handleProcessingStateChanged(RSS::AutoDownloader::instance()->isProcessingEnabled());

    connect(RSS::AutoDownloader::instance(), &RSS::AutoDownloader::processingStateChanged
            , this, &AutomatedRssDownloader::handleProcessingStateChanged);
}

AutomatedRssDownloader::~AutomatedRssDownloader()
{
    // Save current item on exit
    saveEditedRule();
    saveSettings();

    delete m_headerActions;
    delete m_ui;
    delete m_episodeRegex;
}

QWidget *AutomatedRssDownloader::headerActions() const
{
    return m_headerActions;
}

bool AutomatedRssDownloader::eventFilter(QObject *object, QEvent *event)
{
    if ((object == m_ui->ruleScrollArea->viewport()) && (event->type() == QEvent::Resize))
    {
        // Two fields need enough space next to each other
        const bool isNarrow = static_cast<QResizeEvent *>(event)->size().width() < NARROW_FORM_WIDTH;
        m_ui->episodeLayout->setDirection(isNarrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }
    return QWidget::eventFilter(object, event);
}

void AutomatedRssDownloader::hideEvent(QHideEvent *event)
{
    // Another page is shown now, and the rule is used from now on
    saveEditedRule();
    QWidget::hideEvent(event);
}

void AutomatedRssDownloader::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);

    // On a small page the matching articles are below the rule
    const bool isNarrow = (width() < NARROW_PAGE_WIDTH);
    const bool isInSplitter = (m_ui->mainSplitter->indexOf(m_ui->matchesPane) >= 0);
    if (isNarrow && isInSplitter)
    {
        m_ui->narrowMatchesLayout->addWidget(m_ui->matchesPane);
        m_ui->matchesPane->layout()->setContentsMargins(0, 0, 0, 0);
        m_ui->matchingArticlesTree->setMinimumHeight(NARROW_MATCHES_HEIGHT);
        m_ui->matchesPane->show();
    }
    else if (!isNarrow && !isInSplitter)
    {
        m_ui->mainSplitter->addWidget(m_ui->matchesPane);
        m_ui->matchesPane->layout()->setContentsMargins(12, 16, 0, 0);
        m_ui->matchingArticlesTree->setMinimumHeight(0);
        m_ui->matchesPane->show();
    }

    if (isNarrow)
        m_ui->mainSplitter->setSizes({RULES_WIDTH_NARROW, (width() - RULES_WIDTH_NARROW)});
    else if (!m_isSplitterMoved || !isInSplitter)
        m_ui->mainSplitter->setSizes({RULES_WIDTH, (width() - RULES_WIDTH - MATCHES_WIDTH), MATCHES_WIDTH});
}

void AutomatedRssDownloader::saveSettings()
{
    if (m_isSplitterMoved && (m_ui->mainSplitter->count() == 3))
        m_storeMainSplitterState = m_ui->mainSplitter->saveState();
}

void AutomatedRssDownloader::updateRuleState()
{
    const bool hasRules = (m_ui->ruleList->count() > 0);
    m_ui->ruleStack->setCurrentWidget(hasRules ? m_ui->rulePage : static_cast<QWidget *>(m_noRulesState));
    m_ui->rulesPane->setVisible(hasRules);
    m_ui->matchesPane->setVisible(hasRules);
}

void AutomatedRssDownloader::createRuleItem(const RSS::AutoDownloadRule &rule)
{
    QListWidgetItem *item = new QListWidgetItem(rule.name(), m_ui->ruleList);
    m_itemsByRuleName.insert(rule.name(), item);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(rule.isEnabled() ? Qt::Checked : Qt::Unchecked);
}

void AutomatedRssDownloader::loadFeedList()
{
    const QSignalBlocker feedListSignalBlocker(m_ui->listFeeds);

    for (const auto *feed : asConst(RSS::Session::instance()->feeds()))
    {
        QListWidgetItem *item = new QListWidgetItem(feed->name(), m_ui->listFeeds);
        item->setData(Qt::UserRole, feed->url());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
    }

    updateFeedList();
}

void AutomatedRssDownloader::updateFeedList()
{
    const QSignalBlocker feedListSignalBlocker(m_ui->listFeeds);

    QList<QListWidgetItem *> selection;

    if (m_currentRuleItem)
        selection << m_currentRuleItem;
    else
        selection = m_ui->ruleList->selectedItems();

    bool enable = !selection.isEmpty();

    for (int i = 0; i < m_ui->listFeeds->count(); ++i)
    {
        QListWidgetItem *item = m_ui->listFeeds->item(i);
        const QString feedURL = item->data(Qt::UserRole).toString();
        item->setHidden(!enable);

        bool allEnabled = true;
        bool anyEnabled = false;

        for (const QListWidgetItem *ruleItem : asConst(selection))
        {
            const auto rule = RSS::AutoDownloader::instance()->ruleByName(ruleItem->text());
            if (rule.feedURLs().contains(feedURL))
                anyEnabled = true;
            else
                allEnabled = false;
        }

        if (anyEnabled && allEnabled)
            item->setCheckState(Qt::Checked);
        else if (anyEnabled)
            item->setCheckState(Qt::PartiallyChecked);
        else
            item->setCheckState(Qt::Unchecked);
    }

    m_ui->listFeeds->sortItems();
    // The page scrolls, not the list
    const int rowHeight = (m_ui->listFeeds->count() > 0) ? m_ui->listFeeds->sizeHintForRow(0) : 0;
    m_ui->listFeeds->setFixedHeight(rowHeight * m_ui->listFeeds->count());
    m_ui->lblListFeeds->setEnabled(enable);
    m_ui->listFeeds->setEnabled(enable);
}

void AutomatedRssDownloader::updateRuleDefinitionBox()
{
    const QList<QListWidgetItem *> selection = m_ui->ruleList->selectedItems();
    QListWidgetItem *currentRuleItem = ((selection.count() == 1) ? selection.first() : nullptr);

    if (m_currentRuleItem != currentRuleItem)
    {
        saveEditedRule(); // Save previous rule first
        m_currentRuleItem = currentRuleItem;
        //m_ui->ruleList->setCurrentItem(m_currentRuleItem);
    }

    // Update rule definition box
    if (m_currentRuleItem)
    {
        m_currentRule = RSS::AutoDownloader::instance()->ruleByName(m_currentRuleItem->text());
        m_ui->labelRuleName->setText(Utils::Gui::breakableName(m_currentRule.name()));

        m_ui->prioritySpinBox->setValue(m_currentRule.priority());

        m_addTorrentParamsWidget->setAddTorrentParams(m_currentRule.addTorrentParams());

        m_ui->lineContains->setText(m_currentRule.mustContain());
        m_ui->lineNotContains->setText(m_currentRule.mustNotContain());
        if (!m_currentRule.episodeFilter().isEmpty())
            m_ui->lineEFilter->setText(m_currentRule.episodeFilter());
        else
            m_ui->lineEFilter->clear();
        m_ui->checkRegex->blockSignals(true);
        m_ui->checkRegex->setChecked(m_currentRule.useRegex());
        m_ui->checkRegex->blockSignals(false);
        m_ui->checkSmart->blockSignals(true);
        m_ui->checkSmart->setChecked(m_currentRule.useSmartFilter());
        m_ui->checkSmart->blockSignals(false);
        m_ui->spinIgnorePeriod->setValue(m_currentRule.ignoreDays());
        QDateTime dateTime = m_currentRule.lastMatch();
        QString lMatch;
        if (dateTime.isValid())
            lMatch = tr("Last Match: %1 days ago").arg(dateTime.daysTo(QDateTime::currentDateTime()));
        else
            lMatch = tr("Last Match: Unknown");
        m_ui->lblLastMatch->setText(lMatch);
        updateMustLineValidity();
        updateMustNotLineValidity();
        updateEpisodeFilterValidity();

        updateFieldsToolTips(m_ui->checkRegex->isChecked());
        m_ui->ruleForm->setEnabled(true);
    }
    else
    {
        m_currentRule = RSS::AutoDownloadRule();
        clearRuleDefinitionBox();
        m_ui->labelRuleName->setText((selection.count() > 1) ? tr("%1 rules selected").arg(selection.count()) : QString());
        m_ui->ruleForm->setEnabled(false);
    }

    updateFeedList();
    updateMatchingArticles();
}

void AutomatedRssDownloader::clearRuleDefinitionBox()
{
    m_addTorrentParamsWidget->setAddTorrentParams({});
    m_ui->prioritySpinBox->setValue(0);
    m_ui->lineContains->clear();
    m_ui->lineNotContains->clear();
    m_ui->lineEFilter->clear();
    m_ui->checkRegex->setChecked(false);
    m_ui->checkSmart->setChecked(false);
    m_ui->spinIgnorePeriod->setValue(0);
    updateFieldsToolTips(m_ui->checkRegex->isChecked());
    updateMustLineValidity();
    updateMustNotLineValidity();
    updateEpisodeFilterValidity();
}

void AutomatedRssDownloader::updateEditedRule()
{
    if (!m_currentRuleItem || !m_ui->ruleForm->isEnabled())
        return;

    m_currentRule.setEnabled(m_currentRuleItem->checkState() != Qt::Unchecked);
    m_currentRule.setPriority(m_ui->prioritySpinBox->value());
    m_currentRule.setUseRegex(m_ui->checkRegex->isChecked());
    m_currentRule.setUseSmartFilter(m_ui->checkSmart->isChecked());
    m_currentRule.setMustContain(m_ui->lineContains->text());
    m_currentRule.setMustNotContain(m_ui->lineNotContains->text());
    m_currentRule.setEpisodeFilter(m_ui->lineEFilter->text());
    m_currentRule.setIgnoreDays(m_ui->spinIgnorePeriod->value());

    m_currentRule.setAddTorrentParams(m_addTorrentParamsWidget->addTorrentParams());
}

void AutomatedRssDownloader::saveEditedRule()
{
    if (!m_currentRuleItem || !m_ui->ruleForm->isEnabled()) return;

    updateEditedRule();
    RSS::AutoDownloader::instance()->setRule(m_currentRule);
}

void AutomatedRssDownloader::onAddRuleBtnClicked()
{
//    saveEditedRule();

    // Ask for a rule name
    const QString ruleName = AutoExpandableDialog::getValidText(this, tr("New rule name"), tr("Please type the name of the new download rule."), {}
            , checkRuleName).value_or(QString());
    if (ruleName.isEmpty())
        return;

    // Clear the current selection, so that only the newly added rule will be selected
    m_ui->ruleList->clearSelection();

    RSS::AutoDownloader::instance()->setRule(RSS::AutoDownloadRule(ruleName));
    m_ui->ruleList->setFocus();
}

void AutomatedRssDownloader::onRemoveRuleBtnClicked()
{
    const QList<QListWidgetItem *> selection = m_ui->ruleList->selectedItems();
    if (selection.isEmpty()) return;

    // Ask for confirmation
    const QString confirmText = ((selection.count() == 1)
                                 ? tr("Are you sure you want to remove the download rule named '%1'?")
                                   .arg(selection.first()->text())
                                 : tr("Are you sure you want to remove the selected download rules?"));
    if (QMessageBox::question(this, tr("Rule deletion confirmation"), confirmText
            , (QMessageBox::Yes | QMessageBox::No), QMessageBox::No) != QMessageBox::Yes)
    {
        return;
    }

    for (const QListWidgetItem *item : selection)
        RSS::AutoDownloader::instance()->removeRule(item->text());
}

void AutomatedRssDownloader::onExportBtnClicked()
{
    if (RSS::AutoDownloader::instance()->rules().isEmpty())
    {
        QMessageBox::warning(this, tr("Invalid action")
                             , tr("The list is empty, there is nothing to export."));
        return;
    }

    QString selectedFilter {m_formatFilterJSON};
    Path path {QFileDialog::getSaveFileName(
                this, tr("Export RSS rules"), QDir::homePath()
                , u"%1;;%2"_s.arg(m_formatFilterJSON, m_formatFilterLegacy), &selectedFilter)};

    if (path.isEmpty()) return;

    const RSS::AutoDownloader::RulesFileFormat format
    {
        (selectedFilter == m_formatFilterJSON)
                ? RSS::AutoDownloader::RulesFileFormat::JSON
                : RSS::AutoDownloader::RulesFileFormat::Legacy
    };

    if (format == RSS::AutoDownloader::RulesFileFormat::JSON)
    {
        if (!path.hasExtension(EXT_JSON))
            path += EXT_JSON;
    }
    else
    {
        if (!path.hasExtension(EXT_LEGACY))
            path += EXT_LEGACY;
    }

    const QByteArray rules = RSS::AutoDownloader::instance()->exportRules(format);
    const nonstd::expected<void, QString> result = Utils::IO::saveToFile(path, rules);
    if (!result)
    {
        QMessageBox::critical(this, tr("I/O Error")
            , tr("Failed to create the destination file. Reason: %1").arg(result.error()));
    }
}

void AutomatedRssDownloader::onImportBtnClicked()
{
    QString selectedFilter {m_formatFilterJSON};
    const Path path {QFileDialog::getOpenFileName(
                    this, tr("Import RSS rules"), QDir::homePath()
                    , u"%1;;%2"_s.arg(m_formatFilterJSON, m_formatFilterLegacy), &selectedFilter)};

    const int fileMaxSize = 10 * 1024 * 1024;
    const auto readResult = Utils::IO::readFile(path, fileMaxSize);
    if (!readResult)
    {
        if (readResult.error().status == Utils::IO::ReadError::NotExist)
            return;

        QMessageBox::critical(this, tr("Import error")
            , tr("Failed to read the file. %1").arg(readResult.error().message));
        return;
    }

    const RSS::AutoDownloader::RulesFileFormat format
    {
        (selectedFilter == m_formatFilterJSON)
                ? RSS::AutoDownloader::RulesFileFormat::JSON
                : RSS::AutoDownloader::RulesFileFormat::Legacy
    };

    try
    {
        RSS::AutoDownloader::instance()->importRules(readResult.value(), format);
    }
    catch (const RSS::ParsingError &error)
    {
        QMessageBox::critical(this, tr("Import error")
            , tr("Failed to import the selected rules file. Reason: %1").arg(error.message()));
    }
}

void AutomatedRssDownloader::displayRulesListMenu()
{
    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("Add new rule...")
                    , this, &AutomatedRssDownloader::onAddRuleBtnClicked);

    const QList<QListWidgetItem *> selection = m_ui->ruleList->selectedItems();

    if (!selection.isEmpty())
    {
        if (selection.count() == 1)
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Delete rule")
                            , this, &AutomatedRssDownloader::onRemoveRuleBtnClicked);
            menu->addSeparator();
            menu->addAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Rename rule...")
                , this, &AutomatedRssDownloader::renameSelectedRule);
            menu->addSeparator();
            QAction *cloneAction = menu->addAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("Clone rule...")
                , this, &AutomatedRssDownloader::cloneSelectedRule);
            cloneAction->setToolTip(u"%1\n%2"_s.arg(tr("Clone selected rule to a new rule.")
                , tr("The cloned rule will be set as disabled and the downloaded episodes history will be cleared.")));
            menu->setToolTipsVisible(true);
        }
        else
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s, u"list-remove"_s), tr("Delete selected rules")
                            , this, &AutomatedRssDownloader::onRemoveRuleBtnClicked);
        }

        menu->addSeparator();
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s), tr("Clear downloaded episodes...")
            , this, &AutomatedRssDownloader::clearSelectedRuleDownloadedEpisodeList);
    }

    if (sender() == m_ui->ruleMenuButton)
        menu->popup(m_ui->ruleMenuButton->mapToGlobal(QPoint(0, (m_ui->ruleMenuButton->height() + 4))));
    else
        menu->popup(QCursor::pos());
}

void AutomatedRssDownloader::cloneSelectedRule()
{
    const QList<QListWidgetItem *> selection = m_ui->ruleList->selectedItems();
    if (selection.isEmpty())
        return;

    auto *autoDownloader = RSS::AutoDownloader::instance();
    QListWidgetItem *item = selection.first();
    const QString cloneName = AutoExpandableDialog::getValidText(this, tr("Rule cloning"), tr("Please type the name for the clone of the download rule.")
            , item->text(), checkRuleName).value_or(QString()).trimmed();
    if (cloneName.isEmpty())
        return;

    // Clear the current selection, so that only the newly cloned rule
    // will be selected after cloning and not the original one as well
    m_ui->ruleList->clearSelection();
    // Clone the rule
    autoDownloader->cloneRule(item->text(), cloneName);
}

void AutomatedRssDownloader::renameSelectedRule()
{
    const QList<QListWidgetItem *> selection = m_ui->ruleList->selectedItems();
    if (selection.isEmpty()) return;

    QListWidgetItem *item = selection.first();
    const QString oldName = item->text();
    const QString newName = AutoExpandableDialog::getValidText(this, tr("Rule renaming"), tr("Please type the new rule name"), oldName
            , [&oldName](const QString &text) { return (text.trimmed() == oldName) ? QString() : checkRuleName(text); }).value_or(QString()).trimmed();
    if (newName.isEmpty() || (newName == oldName))
        return;

    // Rename the rule
    RSS::AutoDownloader::instance()->renameRule(oldName, newName);
}

void AutomatedRssDownloader::handleRuleCheckStateChange(QListWidgetItem *ruleItem)
{
    m_ui->ruleList->setCurrentItem(ruleItem);
}

void AutomatedRssDownloader::clearSelectedRuleDownloadedEpisodeList()
{
    const QMessageBox::StandardButton reply = QMessageBox::question(
                this,
                tr("Clear downloaded episodes"),
                tr("Are you sure you want to clear the list of downloaded episodes for the selected rule?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

    if (reply == QMessageBox::Yes)
    {
        m_currentRule.setPreviouslyMatchedEpisodes(QStringList());
        handleRuleDefinitionChanged();
    }
}

void AutomatedRssDownloader::handleFeedCheckStateChange(QListWidgetItem *feedItem)
{
    const QString feedURL = feedItem->data(Qt::UserRole).toString();
    for (QListWidgetItem *ruleItem : asConst(m_ui->ruleList->selectedItems()))
    {
        RSS::AutoDownloadRule rule = (ruleItem == m_currentRuleItem
                                       ? m_currentRule
                                       : RSS::AutoDownloader::instance()->ruleByName(ruleItem->text()));
        QStringList affectedFeeds = rule.feedURLs();
        if ((feedItem->checkState() == Qt::Checked) && !affectedFeeds.contains(feedURL))
            affectedFeeds << feedURL;
        else if ((feedItem->checkState() == Qt::Unchecked) && affectedFeeds.contains(feedURL))
            affectedFeeds.removeOne(feedURL);

        rule.setFeedURLs(affectedFeeds);
        if (ruleItem != m_currentRuleItem)
            RSS::AutoDownloader::instance()->setRule(rule);
        else
            m_currentRule = rule;
    }

    handleRuleDefinitionChanged();
}

void AutomatedRssDownloader::updateMatchingArticles()
{
    m_ui->matchingArticlesTree->clear();

    for (const QListWidgetItem *ruleItem : asConst(m_ui->ruleList->selectedItems()))
    {
        RSS::AutoDownloadRule rule = (ruleItem == m_currentRuleItem
                                       ? m_currentRule
                                       : RSS::AutoDownloader::instance()->ruleByName(ruleItem->text()));
        for (const QString &feedURL : asConst(rule.feedURLs()))
        {
            auto *feed = RSS::Session::instance()->feedByURL(feedURL);
            if (!feed) continue; // feed doesn't exist

            QStringList matchingArticles;
            for (const auto *article : asConst(feed->articles()))
                if (rule.matches(article->data()))
                    matchingArticles << article->title();
            if (!matchingArticles.isEmpty())
                addFeedArticlesToTree(feed, matchingArticles);
        }
    }

    m_treeListEntries.clear();
}

void AutomatedRssDownloader::addFeedArticlesToTree(RSS::Feed *feed, const QStringList &articles)
{
    // Turn off sorting while inserting
    m_ui->matchingArticlesTree->setSortingEnabled(false);

    // Check if this feed is already in the tree
    QTreeWidgetItem *treeFeedItem = nullptr;
    for (int i = 0; i < m_ui->matchingArticlesTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = m_ui->matchingArticlesTree->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toString() == feed->url())
        {
            treeFeedItem = item;
            break;
        }
    }

    // If there is none, create it
    if (!treeFeedItem)
    {
        treeFeedItem = new QTreeWidgetItem(QStringList() << feed->name());
        treeFeedItem->setToolTip(0, feed->name());
        treeFeedItem->setForeground(0, palette().color(QPalette::PlaceholderText));
        treeFeedItem->setData(0, Qt::UserRole, feed->url());
        m_ui->matchingArticlesTree->addTopLevelItem(treeFeedItem);
    }

    // Insert the articles
    for (const QString &article : articles)
    {
        const std::pair<QString, QString> key(feed->name(), article);

        if (!m_treeListEntries.contains(key))
        {
            m_treeListEntries << key;
            QTreeWidgetItem *item = new QTreeWidgetItem(QStringList() << article);
            item->setToolTip(0, article);
            treeFeedItem->addChild(item);
        }
    }

    m_ui->matchingArticlesTree->expandItem(treeFeedItem);
    m_ui->matchingArticlesTree->sortItems(0, Qt::AscendingOrder);
    m_ui->matchingArticlesTree->setSortingEnabled(true);
}

void AutomatedRssDownloader::updateFieldsToolTips(bool regex)
{
    QString tip;
    if (regex)
    {
        tip = u"<p>" + tr("Regex mode: use Perl-compatible regular expressions") + u"</p>";
    }
    else
    {
        tip = u"<p>" + tr("Wildcard mode: you can use") + u"<ul>"
              + u"<li>" + tr("? to match any single character") + u"</li>"
              + u"<li>" + tr("* to match zero or more of any characters") + u"</li>"
              + u"<li>" + tr("Whitespaces count as AND operators (all words, any order)") + u"</li>"
              + u"<li>" + tr("| is used as OR operator") + u"</li></ul></p>"
              + u"<p>" + tr("If word order is important use * instead of whitespace.") + u"</p>";
    }

    // Whether regex or wildcard, warn about a potential gotcha for users.
    // Explanatory string broken over multiple lines for readability (and multiple
    // statements to prevent uncrustify indenting excessively.
    tip += u"<p>";
    tip += tr("An expression with an empty %1 clause (e.g. %2)",
              "We talk about regex/wildcards in the RSS filters section here."
              " So a valid sentence would be: An expression with an empty | clause (e.g. expr|)"
              ).arg(u"<tt>|</tt>"_s, u"<tt>expr|</tt>"_s);
    m_ui->lineContains->setToolTip(tip + tr(" will match all articles.") + u"</p>");
    m_ui->lineNotContains->setToolTip(tip + tr(" will exclude all articles.") + u"</p>");
}

QString AutomatedRssDownloader::expressionError(const QString &text) const
{
    if (text.isEmpty())
        return {};

    const bool isRegex = m_ui->checkRegex->isChecked();
    QStringList tokens;
    if (isRegex)
    {
        tokens << text;
    }
    else
    {
        for (const QString &token : asConst(text.split(u'|')))
            tokens << Utils::String::wildcardToRegexPattern(token);
    }

    for (const QString &token : asConst(tokens))
    {
        const QRegularExpression reg {token, QRegularExpression::CaseInsensitiveOption};
        if (!reg.isValid())
        {
            const QString error = tr("This expression is not valid.");
            return isRegex ? (error + u' ' + tr("Position %1: %2").arg(reg.patternErrorOffset()).arg(reg.errorString())) : error;
        }
    }

    return {};
}

void AutomatedRssDownloader::updateMustLineValidity()
{
    m_ui->containsError->setText(expressionError(m_ui->lineContains->text()));
}

void AutomatedRssDownloader::updateMustNotLineValidity()
{
    m_ui->notContainsError->setText(expressionError(m_ui->lineNotContains->text()));
}

void AutomatedRssDownloader::updateEpisodeFilterValidity()
{
    const QString text = m_ui->lineEFilter->text();
    const bool isValid = text.isEmpty() || m_episodeRegex->match(text).hasMatch();
    m_ui->episodeError->setText(isValid ? QString() : tr("This filter is not valid. Example: %1").arg(u"1x2;8-15;5;30-;"_s));
}

void AutomatedRssDownloader::handleRuleDefinitionChanged()
{
    updateEditedRule();
    updateMatchingArticles();
}

void AutomatedRssDownloader::handleRuleAdded(const QString &ruleName)
{
    createRuleItem(RSS::AutoDownloader::instance()->ruleByName(ruleName));
    updateRuleState();
    if (m_ui->ruleList->selectedItems().isEmpty())
        m_ui->ruleList->setCurrentItem(m_itemsByRuleName.value(ruleName));
}

void AutomatedRssDownloader::handleRuleRenamed(const QString &ruleName, const QString &oldRuleName)
{
    auto *item = m_itemsByRuleName.take(oldRuleName);
    m_itemsByRuleName.insert(ruleName, item);
    if (m_currentRule.name() == oldRuleName)
        m_currentRule.setName(ruleName);
    item->setText(ruleName);
    if (item == m_currentRuleItem)
        m_ui->labelRuleName->setText(Utils::Gui::breakableName(ruleName));
}

void AutomatedRssDownloader::handleRuleChanged(const QString &ruleName)
{
    auto *item = m_itemsByRuleName.value(ruleName);
    if (item && (item != m_currentRuleItem))
        item->setCheckState(RSS::AutoDownloader::instance()->ruleByName(ruleName).isEnabled() ? Qt::Checked : Qt::Unchecked);
}

void AutomatedRssDownloader::handleRuleAboutToBeRemoved(const QString &ruleName)
{
    m_currentRuleItem = nullptr;
    delete m_itemsByRuleName.take(ruleName);
    updateRuleState();
}

void AutomatedRssDownloader::handleProcessingStateChanged(const bool enabled)
{
    m_disabledBanner->setVisible(!enabled);
    m_ui->bannerLayout->setContentsMargins(BANNER_MARGIN, (enabled ? 0 : BANNER_MARGIN), BANNER_MARGIN, 0);
}
