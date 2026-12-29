/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015 Anton Lashkov <lenton_91@mail.ru>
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

#include <QList>
#include <QWidget>

class QAction;
class QBoxLayout;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QVBoxLayout;

class PropertiesWidget;
class SpeedLegend;
class SpeedPlotView;

class SpeedWidget : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SpeedWidget)

public:
    explicit SpeedWidget(PropertiesWidget *parent);
    ~SpeedWidget();

    // Shows the names beside the graph instead of below it
    void setWide(bool wide);

private slots:
    void onPeriodChange(int period);
    void onGraphChange(int id);
    void update();

private:
    void loadSettings();
    void saveSettings() const;

    QVBoxLayout *m_layout = nullptr;
    QHBoxLayout *m_hlayout = nullptr;
    QLabel *m_periodLabel = nullptr;
    QComboBox *m_periodCombobox = nullptr;
    QBoxLayout *m_plotLayout = nullptr;
    SpeedPlotView *m_plot = nullptr;
    SpeedLegend *m_legend = nullptr;

    QPushButton *m_graphsButton = nullptr;
    QMenu *m_graphsMenu = nullptr;
    QList<QAction *> m_graphsMenuActions;
};
