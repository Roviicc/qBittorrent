/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2021 Prince Gupta <guptaprince8832@gmail.com>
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

#include "speedplotview.h"

#include <cmath>

#include <QLocale>
#include <QPainter>
#include <QPen>
#include <QStyle>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/unicodestrings.h"
#include "base/utils/misc.h"
#include "gui/design/designtokens.h"

namespace
{
    // table of supposed nice steps for grid marks to get nice looking quarters of scale
    const qreal roundingTable[] = {1.2, 1.6, 2, 2.4, 2.8, 3.2, 4, 6, 8};

    struct SplitValue
    {
        qreal arg = 0;
        Utils::Misc::SizeUnit unit {};
        qlonglong sizeInBytes() const
        {
            return Utils::Misc::sizeInBytes(arg, unit);
        }
    };

    SplitValue getRoundedYScale(qreal value)
    {
        using Utils::Misc::SizeUnit;

        if (value == 0.0) return {0, SizeUnit::Byte};
        if (value <= 12.0) return {12, SizeUnit::Byte};

        SizeUnit calculatedUnit = SizeUnit::Byte;
        while (value > 1024)
        {
            value /= 1024;
            calculatedUnit = static_cast<SizeUnit>(static_cast<int>(calculatedUnit) + 1);
        }

        if (value > 100)
        {
            const qreal roundedValue {std::ceil(value / 40) * 40};
            return {roundedValue, calculatedUnit};
        }

        if (value > 10)
        {
            const qreal roundedValue {std::ceil(value / 4) * 4};
            return {roundedValue, calculatedUnit};
        }

        for (const auto &roundedValue : roundingTable)
        {
            if (value <= roundedValue)
                return {roundedValue, calculatedUnit};
        }
        return {10.0, calculatedUnit};
    }

    QString formatLabel(const qreal argValue, const Utils::Misc::SizeUnit unit)
    {
        // check is there need for digits after decimal separator
        const int precision = (argValue < 10) ? friendlyUnitPrecision(unit) : 0;
        return QLocale::system().toString(argValue, 'f', precision)
               + QChar::Nbsp + unitString(unit, true);
    }
}

SpeedPlotView::Averager::Averager(const milliseconds duration, const milliseconds resolution)
    : m_resolution {resolution}
    , m_maxDuration {duration}
    , m_sink {static_cast<DataCircularBuffer::size_type>(duration / resolution)}
{
    m_lastSampleTime.start();
}

bool SpeedPlotView::Averager::push(const SampleData &sampleData)
{
    // Accumulator overflow will be hit in worst case on longest used averaging span,
    // defined by resolution. Maximum resolution is 144 seconds
    // Using int32 for accumulator we get overflow when transfer speed reaches 2^31/144 ~~ 14.2 MBytes/s.
    // With quint64 this speed limit is 2^64/144 ~~ 114 PBytes/s.
    // This speed is inaccessible to an ordinary user.
    ++m_counter;
    for (int id = UP; id < NB_GRAPHS; ++id)
        m_accumulator[id] += sampleData[id];

    // system may go to sleep, that can cause very big elapsed interval
    const milliseconds updateInterval {static_cast<int64_t>(BitTorrent::Session::instance()->refreshInterval() * 1.25)};
    const milliseconds maxElapsed {std::max(updateInterval, m_resolution)};
    const milliseconds elapsed {std::min(milliseconds {m_lastSampleTime.elapsed()}, maxElapsed)};
    if (elapsed < m_resolution)
        return false; // still accumulating

    // it is time final averaging calculations
    for (int id = UP; id < NB_GRAPHS; ++id)
        m_accumulator[id] /= m_counter;

    m_currentDuration += elapsed;

    // remove extra data from front if we reached max duration
    if (m_currentDuration > m_maxDuration)
    {
        // once we go above the max duration never go below that
        // otherwise it will cause empty space in graphs
        while (!m_sink.empty()
               && ((m_currentDuration - m_sink.front().duration) >= m_maxDuration))
        {
            m_currentDuration -= m_sink.front().duration;
            m_sink.pop_front();
        }
    }

    // now flush out averaged data
    Q_ASSERT(m_sink.size() < m_sink.capacity());
    m_sink.push_back({elapsed, m_accumulator});

    // reset
    m_accumulator = {};
    m_counter = 0;
    m_lastSampleTime.restart();
    return true;
}

const SpeedPlotView::DataCircularBuffer &SpeedPlotView::Averager::data() const
{
    return m_sink;
}

SpeedPlotView::SpeedPlotView(QWidget *parent)
    : QWidget {parent}
{
    m_properties[UP] = GraphProperties(tr("Total Upload"), Qt::SolidLine);
    m_properties[DOWN] = GraphProperties(tr("Total Download"), Qt::SolidLine);
    m_properties[PAYLOAD_UP] = GraphProperties(tr("Payload Upload"), Qt::DashLine);
    m_properties[PAYLOAD_DOWN] = GraphProperties(tr("Payload Download"), Qt::DashLine);
    m_properties[OVERHEAD_UP] = GraphProperties(tr("Overhead Upload"), Qt::DashDotLine);
    m_properties[OVERHEAD_DOWN] = GraphProperties(tr("Overhead Download"), Qt::DashDotLine);
    m_properties[DHT_UP] = GraphProperties(tr("DHT Upload"), Qt::DashDotDotLine);
    m_properties[DHT_DOWN] = GraphProperties(tr("DHT Download"), Qt::DashDotDotLine);
    m_properties[TRACKER_UP] = GraphProperties(tr("Tracker Upload"), Qt::DotLine);
    m_properties[TRACKER_DOWN] = GraphProperties(tr("Tracker Download"), Qt::DotLine);
}

QString SpeedPlotView::graphName(const GraphID id) const
{
    return m_properties[id].name;
}

bool SpeedPlotView::isGraphEnabled(const GraphID id) const
{
    return m_properties[id].enable;
}

QPen SpeedPlotView::graphPen(const GraphID id) const
{
    // Upload and download follow each other in the list of graphs
    const bool isUpload = ((id % 2) == UP);
    QPen pen {Design::color(isUpload ? Design::Token::StatusUploading : Design::Token::StatusDownloading)};
    pen.setWidthF(2);
    pen.setStyle(m_properties[id].style);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen;
}

void SpeedPlotView::setGraphEnable(GraphID id, bool enable)
{
    m_properties[id].enable = enable;
    update();
}

void SpeedPlotView::pushPoint(const SpeedPlotView::SampleData &point)
{
    for (Averager *averager : {&m_averager5Min, &m_averager30Min
                                , &m_averager6Hour, &m_averager12Hour
                                , &m_averager24Hour})
    {
        if (averager->push(point))
        {
            if (m_currentAverager == averager)
                update();
        }
    }
}

void SpeedPlotView::setPeriod(const TimePeriod period)
{
    switch (period)
    {
    case SpeedPlotView::MIN1:
        m_currentMaxDuration = 1min;
        m_currentAverager = &m_averager5Min;
        break;
    case SpeedPlotView::MIN5:
        m_currentMaxDuration = 5min;
        m_currentAverager = &m_averager5Min;
        break;
    case SpeedPlotView::MIN30:
        m_currentMaxDuration = 30min;
        m_currentAverager = &m_averager30Min;
        break;
    case SpeedPlotView::HOUR3:
        m_currentMaxDuration = 3h;
        m_currentAverager = &m_averager6Hour;
        break;
    case SpeedPlotView::HOUR6:
        m_currentMaxDuration = 6h;
        m_currentAverager = &m_averager6Hour;
        break;
    case SpeedPlotView::HOUR12:
        m_currentMaxDuration = 12h;
        m_currentAverager = &m_averager12Hour;
        break;
    case SpeedPlotView::HOUR24:
        m_currentMaxDuration = 24h;
        m_currentAverager = &m_averager24Hour;
        break;
    }

    update();
}

const SpeedPlotView::DataCircularBuffer &SpeedPlotView::currentData() const
{
    return m_currentAverager->data();
}

quint64 SpeedPlotView::maxYValue() const
{
    const DataCircularBuffer &queue = currentData();

    quint64 maxYValue = 0;
    for (int id = UP; id < NB_GRAPHS; ++id)
    {

        if (!m_properties[static_cast<GraphID>(id)].enable)
            continue;

        milliseconds duration {0};
        for (int i = static_cast<int>(queue.size()) - 1; i >= 0; --i)
        {
            maxYValue = std::max(maxYValue, queue[i].data[id]);
            duration += queue[i].duration;
            if (duration >= m_currentMaxDuration)
                break;
        }
    }

    return maxYValue;
}

void SpeedPlotView::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setFont(Design::font(Design::TextStyle::Caption));
    const QFontMetrics fontMetrics = painter.fontMetrics();
    const SplitValue niceScale = getRoundedYScale(maxYValue());

    // The lines are 2 px wide and need some space at the edges
    const QRect plotRect = rect().adjusted(0, (fontMetrics.height() + 4), 0, -2);

    const int gridLines = 3;
    painter.setPen(QPen(Design::color(Design::Token::BorderDefault), 1));
    for (int i = 0; i <= gridLines; ++i)
    {
        const int y = plotRect.top() + ((i * plotRect.height()) / gridLines);
        painter.drawLine(plotRect.left(), y, plotRect.right(), y);
    }

    // The value of the top line
    if (niceScale.arg > 0)
    {
        painter.setPen(Design::color(Design::Token::TextSecondary));
        painter.drawText(QRect(0, 0, width(), fontMetrics.height()), static_cast<int>(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft))
                , formatLabel(niceScale.arg, niceScale.unit));
    }

    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(plotRect.adjusted(0, -2, 0, 2));

    const DataCircularBuffer &queue = currentData();

    // last point will be drawn at x=0, so we don't need it in the calculation of xTickSize
    const milliseconds lastDuration {queue.empty() ? 0ms : queue.back().duration};
    const qreal xTickSize = static_cast<qreal>(plotRect.width()) / (m_currentMaxDuration - lastDuration).count();
    const qreal yMultiplier = (niceScale.arg == 0) ? 0 : (static_cast<qreal>(plotRect.height()) / niceScale.sizeInBytes());

    for (int id = UP; id < NB_GRAPHS; ++id)
    {
        if (!m_properties[static_cast<GraphID>(id)].enable)
            continue;

        QPolygonF points;
        milliseconds duration {0};

        // averager is duration based, it may go little above the maxDuration
        for (int i = static_cast<int>(queue.size()) - 1; i >= 0; --i)
        {
            points.append({(plotRect.right() - (duration.count() * xTickSize)), (plotRect.bottom() - (queue[i].data[id] * yMultiplier))});

            duration += queue[i].duration;
            if (duration >= m_currentMaxDuration)
                break;
        }

        painter.setPen(graphPen(static_cast<GraphID>(id)));
        painter.drawPolyline(points);
    }
}

SpeedPlotView::GraphProperties::GraphProperties(const QString &name, const Qt::PenStyle style)
    : name {name}
    , style {style}
{
}
