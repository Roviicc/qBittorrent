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

#include <QFrame>
#include <QPointer>
#include <QWidget>

class QAction;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QStackedLayout;

class LineEdit;

// The choices below the filter field: which column to search and how
class FilterOptionsPanel final : public QFrame
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(FilterOptionsPanel)

public:
    explicit FilterOptionsPanel(QWidget *parent = nullptr);

    void addTitle(const QString &text);
    void addSeparator();
    void addOption(QAction *action);

    // The same choices as a menu, for the keyboard
    void popupMenu(const QPoint &position);

private:
    void paintEvent(QPaintEvent *event) override;

    QList<QAction *> m_menuActions;
};

// The bar at the top of a page: title, number of items and the actions of the page.
// It becomes the selection bar when several torrents are selected.
class PageHeader final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PageHeader)

public:
    explicit PageHeader(QWidget *parent = nullptr);

    LineEdit *filterEdit() const;
    QPushButton *displayButton() const;
    QPushButton *detailsButton() const;
    QPushButton *addButton() const;

    void setTitle(const QString &title);
    void setCount(const QString &count);
    // The page owns its actions. Nothing is shown for a null pointer.
    void setPageActions(QWidget *actions);
    void setTransferActionsVisible(bool visible, bool isListEmpty);
    void setSidebarButtonVisible(bool visible);
    void setBackButtonVisible(bool visible);
    void setNarrow(bool narrow);
    void setSelectionCount(int count);
    QPushButton *addSelectionButton(const QString &iconName, const QString &text);

    void showFilterField();
    void setFilterOptions(FilterOptionsPanel *panel);

signals:
    void sidebarRequested();
    void backRequested();
    void selectionCleared();

private:
    bool eventFilter(QObject *object, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void updateItems();
    void positionFilterOptions();

    QStackedLayout *m_stack = nullptr;
    QWidget *m_normalBar = nullptr;
    QWidget *m_selectionBar = nullptr;
    QHBoxLayout *m_normalLayout = nullptr;
    QHBoxLayout *m_selectionLayout = nullptr;
    QPointer<QWidget> m_pageActions;
    QPushButton *m_sidebarButton = nullptr;
    QPushButton *m_backButton = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_countLabel = nullptr;
    LineEdit *m_filterEdit = nullptr;
    QPushButton *m_searchButton = nullptr;
    QPushButton *m_displayButton = nullptr;
    QPushButton *m_detailsButton = nullptr;
    QPushButton *m_addButton = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QList<QPushButton *> m_selectionButtons;
    FilterOptionsPanel *m_filterOptions = nullptr;

    bool m_isNarrow = false;
    bool m_isSidebarButtonVisible = false;
    bool m_areTransferActionsVisible = true;
    bool m_isListEmpty = false;
    bool m_isFilterFieldOpen = false;
};
