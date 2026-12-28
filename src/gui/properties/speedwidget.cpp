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

#include "speedwidget.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/global.h"
#include "base/preferences.h"
#include "base/utils/misc.h"
#include "gui/design/designicons.h"
#include "gui/design/designtokens.h"
#include "propertieswidget.h"
#include "speedplotview.h"

namespace
{
    const int LEGEND_ROW_HEIGHT = 28;
    const int LEGEND_SPACING = 8;
    const int PLOT_HEIGHT = 160;
    const int PLOT_MINIMUM_HEIGHT = 96;
}

// Names of the graphs with their current values
class SpeedLegend final : public QWidget
{
public:
    SpeedLegend(const SpeedPlotView *plot, QWidget *parent)
        : QWidget(parent)
        , m_plot {plot}
    {
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    }

    void setValues(const SpeedPlotView::SampleData &values)
    {
        m_values = values;
        update();
    }

    QSize sizeHint() const override
    {
        return {240, static_cast<int>(enabledGraphs().size() * LEGEND_ROW_HEIGHT)};
    }

private:
    QList<SpeedPlotView::GraphID> enabledGraphs() const
    {
        // Download comes first, as in the rest of the interface
        QList<SpeedPlotView::GraphID> result;
        for (int id = SpeedPlotView::UP; id < SpeedPlotView::NB_GRAPHS; id += 2)
        {
            for (const int graph : {(id + 1), id})
            {
                if (m_plot->isGraphEnabled(static_cast<SpeedPlotView::GraphID>(graph)))
                    result.append(static_cast<SpeedPlotView::GraphID>(graph));
            }
        }
        return result;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        const QFont nameFont = Design::font(Design::TextStyle::Body);
        const QFont valueFont = Design::font(Design::TextStyle::BodyMedium);
        const int iconSize = Design::Size::ICON;
        const int flags = static_cast<int>(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft) | Qt::AlignVCenter) | Qt::TextSingleLine;

        int top = 0;
        for (const SpeedPlotView::GraphID id : asConst(enabledGraphs()))
        {
            const QRect rowRect {0, top, width(), LEGEND_ROW_HEIGHT};
            const auto place = [&](const QRect &logicalRect) { return QStyle::visualRect(layoutDirection(), rowRect, logicalRect); };
            const QRect iconRect = place({0, (top + ((LEGEND_ROW_HEIGHT - iconSize) / 2)), iconSize, iconSize});
            const QPen pen = m_plot->graphPen(id);
            if (id == SpeedPlotView::DOWN)
            {
                Design::paintIcon(&painter, iconRect, u"arrow-down-circle"_s, pen.color());
            }
            else if (id == SpeedPlotView::UP)
            {
                Design::paintIcon(&painter, iconRect, u"arrow-up-circle"_s, pen.color());
            }
            else
            {
                painter.setPen(pen);
                painter.drawLine(QPointF(iconRect.left(), (iconRect.center().y() + 0.5)), QPointF((iconRect.right() + 1), (iconRect.center().y() + 0.5)));
            }

            const QString name = m_plot->graphName(id);
            const int nameWidth = QFontMetrics(nameFont).horizontalAdvance(name);
            const int nameLeft = iconSize + LEGEND_SPACING;
            painter.setPen(Design::color(Design::Token::TextPrimary));
            painter.setFont(nameFont);
            painter.drawText(place({nameLeft, top, nameWidth, LEGEND_ROW_HEIGHT}), flags, name);
            const int valueLeft = nameLeft + nameWidth + LEGEND_SPACING;
            painter.setFont(valueFont);
            painter.drawText(place({valueLeft, top, qMax(0, (width() - valueLeft)), LEGEND_ROW_HEIGHT}), flags
                    , Utils::Misc::friendlyUnit(static_cast<qint64>(m_values[id]), true));
            top += LEGEND_ROW_HEIGHT;
        }
    }

    const SpeedPlotView *m_plot = nullptr;
    SpeedPlotView::SampleData m_values {};
};

SpeedWidget::SpeedWidget(PropertiesWidget *parent)
    : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(16, 16, 16, 16);
    m_layout->setSpacing(16);

    m_hlayout = new QHBoxLayout();
    m_hlayout->setContentsMargins(0, 0, 0, 0);

    m_periodLabel = new QLabel(tr("Period:"));
    m_periodLabel->setForegroundRole(QPalette::PlaceholderText);

    m_periodCombobox = new QComboBox();
    m_periodCombobox->addItem(tr("1 Minute"));
    m_periodCombobox->addItem(tr("5 Minutes"));
    m_periodCombobox->addItem(tr("30 Minutes"));
    m_periodCombobox->addItem(tr("3 Hours"));
    m_periodCombobox->addItem(tr("6 Hours"));
    m_periodCombobox->addItem(tr("12 Hours"));
    m_periodCombobox->addItem(tr("24 Hours"));

    connect(m_periodCombobox, &QComboBox::currentIndexChanged, this, &SpeedWidget::onPeriodChange);

    m_graphsMenu = new QMenu(this);
    m_graphsMenu->addAction(tr("Total Upload"));
    m_graphsMenu->addAction(tr("Total Download"));
    m_graphsMenu->addAction(tr("Payload Upload"));
    m_graphsMenu->addAction(tr("Payload Download"));
    m_graphsMenu->addAction(tr("Overhead Upload"));
    m_graphsMenu->addAction(tr("Overhead Download"));
    m_graphsMenu->addAction(tr("DHT Upload"));
    m_graphsMenu->addAction(tr("DHT Download"));
    m_graphsMenu->addAction(tr("Tracker Upload"));
    m_graphsMenu->addAction(tr("Tracker Download"));

    m_graphsMenuActions = m_graphsMenu->actions();

    for (int id = SpeedPlotView::UP; id < SpeedPlotView::NB_GRAPHS; ++id)
    {
        QAction *action = m_graphsMenuActions.at(id);
        action->setCheckable(true);
        action->setChecked(true);
        connect(action, &QAction::changed, this, [this, id]() { onGraphChange(id); });
    }

    m_graphsButton = new QPushButton(Design::icon(u"more"_s), {}, this);
    m_graphsButton->setProperty("kind", u"ghost"_s);
    m_graphsButton->setToolTip(tr("Select Graphs"));
    m_graphsButton->setAccessibleName(tr("Select Graphs"));
    connect(m_graphsButton, &QPushButton::clicked, this, [this]
    {
        m_graphsMenu->popup(m_graphsButton->mapToGlobal(QPoint(0, (m_graphsButton->height() + 4))));
    });

    m_hlayout->addWidget(m_periodLabel);
    m_hlayout->addWidget(m_periodCombobox);
    m_hlayout->addStretch();
    m_hlayout->addWidget(m_graphsButton);

    m_plot = new SpeedPlotView(this);
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::statsUpdated, this, &SpeedWidget::update);

    m_plot->setMinimumHeight(PLOT_MINIMUM_HEIGHT);
    m_plot->setMaximumHeight(PLOT_HEIGHT);
    m_legend = new SpeedLegend(m_plot, this);

    m_plotLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_plotLayout->setSpacing(24);
    m_plotLayout->addWidget(m_plot, 1);
    m_plotLayout->addWidget(m_legend, 0, Qt::AlignTop);

    m_layout->addLayout(m_hlayout);
    m_layout->addLayout(m_plotLayout);
    m_layout->addStretch();

    loadSettings();
}

SpeedWidget::~SpeedWidget()
{
    qDebug("SpeedWidget::~SpeedWidget() ENTER");
    saveSettings();
    qDebug("SpeedWidget::~SpeedWidget() EXIT");
}

void SpeedWidget::update()
{
    const BitTorrent::SessionStatus &btStatus = BitTorrent::Session::instance()->status();

    SpeedPlotView::SampleData sampleData;
    sampleData[SpeedPlotView::UP] = btStatus.uploadRate;
    sampleData[SpeedPlotView::DOWN] = btStatus.downloadRate;
    sampleData[SpeedPlotView::PAYLOAD_UP] = btStatus.payloadUploadRate;
    sampleData[SpeedPlotView::PAYLOAD_DOWN] = btStatus.payloadDownloadRate;
    sampleData[SpeedPlotView::OVERHEAD_UP] = btStatus.ipOverheadUploadRate;
    sampleData[SpeedPlotView::OVERHEAD_DOWN] = btStatus.ipOverheadDownloadRate;
    sampleData[SpeedPlotView::DHT_UP] = btStatus.dhtUploadRate;
    sampleData[SpeedPlotView::DHT_DOWN] = btStatus.dhtDownloadRate;
    sampleData[SpeedPlotView::TRACKER_UP] = btStatus.trackerUploadRate;
    sampleData[SpeedPlotView::TRACKER_DOWN] = btStatus.trackerDownloadRate;

    m_plot->pushPoint(sampleData);
    m_legend->setValues(sampleData);
}

void SpeedWidget::onPeriodChange(int period)
{
    m_plot->setPeriod(static_cast<SpeedPlotView::TimePeriod>(period));
}

void SpeedWidget::onGraphChange(int id)
{
    QAction *action = m_graphsMenuActions.at(id);
    m_plot->setGraphEnable(static_cast<SpeedPlotView::GraphID>(id), action->isChecked());
    m_legend->updateGeometry();
    m_legend->update();
}

void SpeedWidget::setWide(const bool wide)
{
    m_plotLayout->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
}

void SpeedWidget::loadSettings()
{
    Preferences *preferences = Preferences::instance();

    const int periodIndex = preferences->getSpeedWidgetPeriod();
    m_periodCombobox->setCurrentIndex(periodIndex);
    onPeriodChange(periodIndex);

    for (int id = SpeedPlotView::UP; id < SpeedPlotView::NB_GRAPHS; ++id)
    {
        QAction *action = m_graphsMenuActions.at(id);
        const bool enable = preferences->getSpeedWidgetGraphEnable(id);

        action->setChecked(enable);
        m_plot->setGraphEnable(static_cast<SpeedPlotView::GraphID>(id), enable);
    }
}

void SpeedWidget::saveSettings() const
{
    Preferences *preferences = Preferences::instance();

    preferences->setSpeedWidgetPeriod(m_periodCombobox->currentIndex());

    for (int id = SpeedPlotView::UP; id < SpeedPlotView::NB_GRAPHS; ++id)
    {
        QAction *action = m_graphsMenuActions.at(id);
        preferences->setSpeedWidgetGraphEnable(id, action->isChecked());
    }
}
