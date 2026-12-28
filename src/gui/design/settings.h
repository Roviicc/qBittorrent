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

#include <QPointer>
#include <QScrollArea>
#include <QWidget>

class QAbstractButton;
class QLabel;
class QPushButton;
class QVBoxLayout;

// One setting: the name, an optional explanation and the field or switch.
// The first label is the name, and its buddy is the field.
class SettingRow final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SettingRow)

public:
    explicit SettingRow(QWidget *parent = nullptr);
    // `text` can have links
    SettingRow(const QString &text, QWidget *field, QWidget *parent = nullptr);

    // Some settings do not exist on every system
    void setAvailable(bool value);
    bool isAvailable() const;
    bool matches(const QString &text) const;
    // Hides the row while the user searches for other settings
    void setFilteredOut(bool value);

private:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

    void initialize();
    void updateNameLabel();
    void updateVisibility();

    QPointer<QLabel> m_nameLabel;
    QPointer<QWidget> m_field;
    bool m_isInitialized = false;
    bool m_isAvailable = true;
    bool m_isFilteredOut = false;
};

// Holds rows and paints the lines between them
class SettingsCard final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SettingsCard)

public:
    explicit SettingsCard(QWidget *parent = nullptr);

    void addRow(QWidget *row);

private:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
};

// The title, an optional text and a card with settings
class SettingsSection final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SettingsSection)

public:
    explicit SettingsSection(QWidget *parent = nullptr);
    explicit SettingsSection(const QString &title, const QString &caption = {}, QWidget *parent = nullptr);

    SettingsCard *card() const;
    void setAvailable(bool value);
    // Returns the number of settings that match. An empty text shows everything.
    int setFilter(const QString &text);

private:
    bool event(QEvent *event) override;

    bool m_isAvailable = true;
};

// A page of settings. The sections stand in a column of limited width.
class SettingsPage final : public QScrollArea
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SettingsPage)

public:
    explicit SettingsPage(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    // The name of the page is in the page header of a narrow window
    void setNarrow(bool value);
    int setFilter(const QString &text);

private:
    bool event(QEvent *event) override;
    void updateMargins();

    QLabel *m_titleLabel = nullptr;
    bool m_isNarrow = false;
};

// The end of a card with settings that do not change at once
class ApplyBar final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ApplyBar)

public:
    explicit ApplyBar(QWidget *parent = nullptr);

    void setPending(bool value);

signals:
    void applied();
    void canceled();

private:
    QPushButton *m_cancelButton = nullptr;
    QPushButton *m_applyButton = nullptr;
};
