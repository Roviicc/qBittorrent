/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2011  Christophe Dumez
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

#include "executionlogwidget.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>

#include "base/global.h"
#include "design/designicons.h"
#include "design/emptystate.h"
#include "design/feedback.h"
#include "design/pageactions.h"
#include "log/logfiltermodel.h"
#include "log/loglistview.h"
#include "log/logmodel.h"
#include "log/problemswidget.h"
#include "uithememanager.h"

ExecutionLogWidget::ExecutionLogWidget(const Log::MsgTypes types, const QList<QAction *> &typeActions, QWidget *parent)
    : QWidget(parent)
    , m_messageFilterModel {new LogFilterModel(types, this)}
    , m_messageView {new LogListView}
    , m_tabs {new QTabBar}
    , m_pages {new QStackedWidget}
    , m_problemsWidget {new ProblemsWidget(this)}
    , m_headerActions {new PageActions}
    , m_typeActions {typeActions}
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(4);
    auto *tabsLayout = new QHBoxLayout;
    tabsLayout->setContentsMargins(12, 0, 12, 0);
    tabsLayout->addWidget(m_tabs);
    layout->addLayout(tabsLayout);
    layout->addWidget(m_pages, 1);
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);

    auto *messageModel = new LogMessageModel(this);
    m_messageFilterModel->setSourceModel(messageModel);
    m_messageView->setModel(m_messageFilterModel);
    m_generalPage = createPage(m_messageView, messageModel, tr("No messages in this list"));
    connect(m_messageView, &LogListView::customContextMenuRequested, this, [this, messageModel] { displayContextMenu(m_messageView, messageModel); });

    auto *peerModel = new LogPeerModel(this);
    auto *peerView = new LogListView;
    peerView->setModel(peerModel);
    QWidget *peerPage = createPage(peerView, peerModel, tr("No blocked IPs"));
    connect(peerView, &LogListView::customContextMenuRequested, this, [this, peerView, peerModel] { displayContextMenu(peerView, peerModel); });

    const auto addTab = [this](QWidget *page, const QString &title)
    {
        m_pages->addWidget(page);
        m_tabs->addTab(title);
    };
    addTab(m_problemsWidget, tr("Problems"));
    addTab(m_generalPage, tr("General"));
    addTab(peerPage, tr("Blocked IPs"));
    connect(m_tabs, &QTabBar::currentChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_tabs->setCurrentIndex(m_pages->indexOf(m_generalPage));

    for (QAction *action : typeActions)
        m_headerActions->addActionButton(action);
    m_copyAction = new QAction(tr("Copy all"), this);
    connect(m_copyAction, &QAction::triggered, this, [this]
    {
        m_messageView->copyAll();
        Toast::show(window(), Toast::Type::Success, tr("The messages were copied."));
    });
    m_headerActions->addActionButton(m_copyAction, u"copy"_s, {});
    m_clearAction = new QAction(tr("Clear all"), this);
    connect(m_clearAction, &QAction::triggered, Logger::instance(), &Logger::clearProblems);
    m_headerActions->addActionButton(m_clearAction);
    m_headerActions->hide();

    connect(m_pages, &QStackedWidget::currentChanged, this, &ExecutionLogWidget::updateActions);
    connect(Logger::instance(), &Logger::problemsChanged, this, &ExecutionLogWidget::updateProblemsTab);
    updateProblemsTab();
    updateActions();
}

ExecutionLogWidget::~ExecutionLogWidget()
{
    delete m_headerActions;
}

void ExecutionLogWidget::setMessageTypes(const Log::MsgTypes types)
{
    m_messageFilterModel->setMessageTypes(types);
}

void ExecutionLogWidget::showProblems()
{
    if (!Logger::instance()->problems().isEmpty())
        m_tabs->setCurrentIndex(m_pages->indexOf(m_problemsWidget));
}

QWidget *ExecutionLogWidget::headerActions() const
{
    return m_headerActions;
}

ProblemsWidget *ExecutionLogWidget::problemsWidget() const
{
    return m_problemsWidget;
}

QWidget *ExecutionLogWidget::createPage(LogListView *view, const BaseLogModel *model, const QString &emptyTitle)
{
    view->setContextMenuPolicy(Qt::CustomContextMenu);

    auto *listPage = new QWidget;
    auto *limitLabel = new QLabel(tr("Older messages were removed."));
    limitLabel->setProperty("textStyle", u"secondary"_s);
    limitLabel->setContentsMargins(8, 8, 8, 12);
    auto *listLayout = new QVBoxLayout(listPage);
    listLayout->setContentsMargins(8, 0, 8, 0);
    listLayout->setSpacing(0);
    listLayout->addWidget(view, 1);
    listLayout->addWidget(limitLabel);

    auto *emptyState = new EmptyState(u"file-text"_s);
    emptyState->setTitle(emptyTitle);

    auto *page = new QStackedWidget;
    page->addWidget(listPage);
    page->addWidget(emptyState);

    const auto update = [page, listPage, emptyState, limitLabel, view, model]
    {
        const bool isEmpty = (view->model()->rowCount() == 0);
        page->setCurrentWidget(isEmpty ? static_cast<QWidget *>(emptyState) : listPage);
        limitLabel->setVisible(model->hasDroppedMessages());
    };
    connect(view->model(), &QAbstractItemModel::rowsInserted, page, update);
    connect(view->model(), &QAbstractItemModel::rowsRemoved, page, update);
    connect(view->model(), &QAbstractItemModel::modelReset, page, update);
    connect(view->model(), &QAbstractItemModel::layoutChanged, page, update);
    update();

    return page;
}

void ExecutionLogWidget::displayContextMenu(LogListView *view, BaseLogModel *model)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    // only show copy action if any of the row is selected
    if (view->selectionModel()->hasSelection())
    {
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("Copy")
            , view, &LogListView::copySelection);
    }

    menu->addAction(UIThemeManager::instance()->getIcon(u"edit-clear"_s), tr("Clear")
        , model, &BaseLogModel::reset);

    menu->popup(QCursor::pos());
}

void ExecutionLogWidget::updateProblemsTab()
{
    m_tabs->setTabVisible(m_pages->indexOf(m_problemsWidget), !Logger::instance()->problems().isEmpty());
}

void ExecutionLogWidget::updateActions()
{
    const QWidget *page = m_pages->currentWidget();
    const bool isGeneral = (page == m_generalPage);
    m_copyAction->setVisible(isGeneral);
    m_clearAction->setVisible(page == m_problemsWidget);
    m_headerActions->setActionsVisible(m_typeActions, isGeneral);
}
