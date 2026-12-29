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


#pragma once

#include <QPointer>
#include <QWidget>

#include "base/logger.h"

class QAction;
class QStackedWidget;
class QTabBar;

class BaseLogModel;
class EmptyState;
class LogFilterModel;
class LogListView;
class PageActions;
class ProblemsWidget;

class ExecutionLogWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ExecutionLogWidget)

public:
    ExecutionLogWidget(Log::MsgTypes types, const QList<QAction *> &typeActions, QWidget *parent);
    ~ExecutionLogWidget() override;

    void setMessageTypes(Log::MsgTypes types);
    void showProblems();

    // Shown in the page header
    QWidget *headerActions() const;
    ProblemsWidget *problemsWidget() const;

private:
    QWidget *createPage(LogListView *view, const BaseLogModel *model, const QString &emptyTitle);
    void displayContextMenu(LogListView *view, BaseLogModel *model);
    void updateProblemsTab();
    void updateActions();

    LogFilterModel *m_messageFilterModel = nullptr;
    LogListView *m_messageView = nullptr;
    QTabBar *m_tabs = nullptr;
    QStackedWidget *m_pages = nullptr;
    ProblemsWidget *m_problemsWidget = nullptr;
    QWidget *m_generalPage = nullptr;

    // The header becomes the parent, so it can delete them first
    QPointer<PageActions> m_headerActions;
    QList<QAction *> m_typeActions;
    QAction *m_copyAction = nullptr;
    QAction *m_clearAction = nullptr;
};
