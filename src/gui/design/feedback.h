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

#include <functional>

#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

class QBoxLayout;
class QHBoxLayout;
class QLabel;

// The reason why a field cannot be used. It stands under the field, and the field gets a red outline.
class FieldError final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(FieldError)

public:
    explicit FieldError(QWidget *parent = nullptr);

    void setField(QWidget *field);
    // An empty text means that the field is right
    void setText(const QString &text);
    bool isActive() const;

private:
    void paintEvent(QPaintEvent *event) override;

    QLabel *m_label = nullptr;
    QPointer<QWidget> m_field;
};

// A message inside of a page or a dialog, with an action if there is something to do
class Banner final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Banner)

public:
    enum class Type
    {
        Info,
        Warning,
        Error
    };

    explicit Banner(Type type, QWidget *parent = nullptr);

    void setText(const QString &text);
    // The buttons stand under the text when the banner is in a narrow place
    void setNarrow(bool value);
    QPushButton *addButton(const QString &text);

private:
    void paintEvent(QPaintEvent *event) override;

    const Type m_type;
    QLabel *m_label = nullptr;
    QBoxLayout *m_layout = nullptr;
    QHBoxLayout *m_buttonsLayout = nullptr;
};

// Opens and closes a part of a form that is rarely needed
class DisclosureButton final : public QPushButton
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DisclosureButton)

public:
    explicit DisclosureButton(QWidget *parent = nullptr);

    void setContent(QWidget *content);
    void setExpanded(bool value);

private:
    void revealContent();

    QPointer<QWidget> m_content;
};

// A short message in the corner of the main window. It goes away by itself.
class Toast final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Toast)

public:
    enum class Type
    {
        Plain,
        Info,
        Success,
        Error
    };

    // There is one message at a time. A new one takes the place of the last one.
    static Toast *show(QWidget *window, Type type, const QString &text, const QString &actionText = {});
    // Tells what was removed. The window of the widget shows it, with a button that brings it back
    static void showRemoved(const QWidget *widget, const QString &text, const std::function<void ()> &undo);
    static QString removedText(const QString &name);

    void leave();

signals:
    void actionTriggered();
    // The message went away and the action was not used
    void expired();

private:
    Toast(QWidget *window, Type type, const QString &text, const QString &actionText);

    bool eventFilter(QObject *object, QEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    QPoint restPosition() const;
    void useAction();

    const Type m_type;
    QPushButton *m_button = nullptr;
    QPointer<QWidget> m_lastFocusWidget;
    QTimer m_timer;
    bool m_isLeaving = false;
    bool m_isActionUsed = false;
};
