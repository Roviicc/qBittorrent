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

#include <QAbstractButton>
#include <QCheckBox>
#include <QPointer>
#include <QWidget>

class QMenu;
class QVBoxLayout;

// A row of the sidebar that opens a page or a panel
class SidebarButton final : public QAbstractButton
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SidebarButton)

public:
    SidebarButton(const QString &iconName, const QString &text, QWidget *parent = nullptr);

    void setIconName(const QString &iconName);
    void setCount(int count);
    // A button that shows or hides more rows is not highlighted while it is checked
    void setHighlightedWhenChecked(bool value);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

private:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    int m_count = 0;
    bool m_isHighlightedWhenChecked = true;
};

// The title of a group of rows. It opens and closes the group.
class SidebarSectionButton final : public QCheckBox
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SidebarSectionButton)

public:
    using QCheckBox::QCheckBox;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

private:
    bool hitButton(const QPoint &pos) const override;
    void paintEvent(QPaintEvent *event) override;
};

// The logo with the name. It opens the application menu.
class AppMenuButton final : public QAbstractButton
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AppMenuButton)

public:
    explicit AppMenuButton(QWidget *parent = nullptr);

    void setMenu(QMenu *menu);
    void showMenu();

    QSize sizeHint() const override;

private:
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    QMenu *m_menu = nullptr;
};

class NavigationSidebar final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(NavigationSidebar)

public:
    explicit NavigationSidebar(QWidget *parent = nullptr);

    AppMenuButton *appMenuButton() const;
    SidebarButton *connectionButton() const;
    SidebarButton *optionsButton() const;

    SidebarButton *addPage(const QString &iconName, const QString &text);
    // The part of the sidebar that belongs to the current page, for example the filters of the transfer list.
    // Nothing is shown for a null pointer.
    void setPageContent(QWidget *widget);
    // Without the navigation only the content and the connection status are shown
    void setNavigationVisible(bool value);

private:
    void paintEvent(QPaintEvent *event) override;

    QWidget *m_navigation = nullptr;
    AppMenuButton *m_appMenuButton = nullptr;
    SidebarButton *m_connectionButton = nullptr;
    SidebarButton *m_optionsButton = nullptr;
    QVBoxLayout *m_pagesLayout = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QPointer<QWidget> m_pageContent;
};
