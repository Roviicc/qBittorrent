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

#include <QBoxLayout>
#include <QObject>
#include <QPointer>
#include <QSize>

class QDialog;
class QDialogButtonBox;
class QLabel;
class QMessageBox;
class QToolButton;
class QVariantAnimation;

class DialogBackdrop;
class DialogSurface;

// Gives a dialog the look of the design file: a rounded surface with the title inside,
// the main button at the end of a separate footer, and a darkened window behind it.
//
// Attach it in the constructor of the dialog, after its layout is complete. The button box
// is taken out of the layout and becomes the footer. The rest of the layout becomes the body.
// A dialog that is a window of its own keeps the title bar of the system.
class DialogFrame final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DialogFrame)

public:
    explicit DialogFrame(QDialog *dialog);
    ~DialogFrame() override;

    // Message boxes build their layout late. The window has to be prepared before it exists,
    // and the frame is attached when the message box is about to be shown.
    static void prepareMessageBox(QMessageBox *messageBox);
    static void attachToMessageBox(QMessageBox *messageBox);

    void setSubtitle(const QString &text);
    void setCloseButtonVisible(bool value);

    // The body reaches the edges of the dialog and has a line above it
    void setBodyFlush();
    // Shown between the title and the body
    void insertBanner(QWidget *widget);
    // Adds a widget to the start of the footer
    void addFooterWidget(QWidget *widget);

    // The place between the title and the footer, in the coordinates of the dialog
    QRect bodyRect() const;

    // Sizes without the shadow. Only these sizes may be stored in the settings.
    QSize size() const;
    void resize(const QSize &size);
    void setFixedWidth(int width);

private:
    bool eventFilter(QObject *object, QEvent *event) override;

    void updateTitle();
    void fitHeight();
    void onShown();
    void onHidden();
    void showBackdrop();
    Qt::Edges resizeEdges(const QPoint &pos) const;
    QSize extraSize() const;

    QDialog *m_dialog = nullptr;
    DialogSurface *m_surface = nullptr;
    QWidget *m_header = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_subtitleLabel = nullptr;
    QToolButton *m_closeButton = nullptr;
    QWidget *m_headerLine = nullptr;
    QWidget *m_body = nullptr;
    QList<const QObject *> m_banners;
    QBoxLayout *m_surfaceLayout = nullptr;
    QBoxLayout *m_footerLayout = nullptr;
    QVariantAnimation *m_animation = nullptr;
    QPointer<DialogBackdrop> m_backdrop;
    int m_fittedHeight = -1;
    const bool m_isFramed = false;
};
