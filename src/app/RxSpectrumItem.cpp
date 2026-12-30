// SPDX-License-Identifier: GPL-3.0-or-later
#include "RxSpectrumItem.h"

#include <QHoverEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <array>
#include <cmath>

namespace sdr4atv {

namespace {

constexpr int kLines = 160;

// Dark blue, cyan, yellow, white: level 0..255 to colour
const std::array<QRgb, 256>& palette()
{
    static const std::array<QRgb, 256> table = [] {
        struct Stop {
            double at;
            int r, g, b;
        };
        static const Stop stops[] = { { 0.0, 8, 11, 18 },     { 0.25, 14, 42, 82 },  { 0.5, 26, 116, 168 },
                                      { 0.7, 79, 195, 247 }, { 0.87, 255, 214, 102 }, { 1.0, 255, 250, 240 } };
        std::array<QRgb, 256> t{};
        for (int i = 0; i < 256; i++) {
            const double v = i / 255.0;
            const Stop* a = stops;
            while (a[1].at < v)
                a++;
            const double k = (v - a[0].at) / (a[1].at - a[0].at);
            t[size_t(i)] = qRgb(int(a[0].r + k * (a[1].r - a[0].r)), int(a[0].g + k * (a[1].g - a[0].g)),
                                int(a[0].b + k * (a[1].b - a[0].b)));
        }
        return t;
    }();
    return table;
}

} // namespace

RxSpectrumItem::RxSpectrumItem(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    connect(this, &RxSpectrumItem::viewChanged, this, [this] { update(); });
}

void RxSpectrumItem::setCentreHz(qreal hz)
{
    if (hz == m_centre)
        return;
    m_centre = hz;
    m_waterfall = {}; // the lines above were at other frequencies
    emit viewChanged();
}

void RxSpectrumItem::setSpanHz(qreal hz)
{
    if (hz == m_span)
        return;
    m_span = hz;
    m_waterfall = {};
    emit viewChanged();
}

void RxSpectrumItem::setValues(const QList<qreal>& v)
{
    m_values = v;
    if (v.isEmpty()) {
        m_waterfall = {};
    } else {
        QList<qreal> sorted = v;
        std::sort(sorted.begin(), sorted.end());
        const qreal floor = sorted[int(sorted.size() * 0.15)], peak = sorted[int(sorted.size() * 0.995)];
        const bool first = m_waterfall.isNull();
        const qreal k = first ? 1.0 : 0.08;
        m_floor += k * (floor - 4.0 - m_floor);
        m_top += k * (std::max(peak + 6.0, floor + 26.0) - m_top);
        addLine();
    }
    emit valuesChanged();
    update();
}

void RxSpectrumItem::addLine()
{
    const int n = int(m_values.size());
    if (m_waterfall.isNull() || m_waterfall.width() != n) {
        m_waterfall = QImage(n, kLines, QImage::Format_RGB32);
        m_waterfall.fill(palette()[0]);
        m_line = 0;
    }
    m_line = (m_line + kLines - 1) % kLines;
    auto* line = reinterpret_cast<QRgb*>(m_waterfall.scanLine(m_line));
    const qreal scale = 255.0 / std::max(1.0, m_top - m_floor);
    for (int i = 0; i < n; i++)
        line[i] = palette()[size_t(std::clamp(int((m_values[i] - m_floor) * scale), 0, 255))];
}

QRectF RxSpectrumItem::plot() const { return boundingRect().adjusted(34, 4, -4, -18); }

qreal RxSpectrumItem::toHz(qreal x) const
{
    const QRectF r = plot();
    return m_centre + ((x - r.left()) / r.width() - 0.5) * m_span;
}

qreal RxSpectrumItem::toX(qreal hz) const
{
    const QRectF r = plot();
    return r.left() + ((hz - m_centre) / m_span + 0.5) * r.width();
}

QString RxSpectrumItem::label(qreal hz, int decimals) const
{
    const qreal air = m_oscillator <= 0 ? hz : m_below ? m_oscillator - hz : m_oscillator + hz;
    return QString::number(air / 1e6, 'f', decimals);
}

void RxSpectrumItem::paint(QPainter* p)
{
    const QRectF r = plot();
    if (r.width() < 40 || r.height() < 40)
        return;
    QFont f = p->font();
    f.setPixelSize(10);
    p->setFont(f);
    const qreal split = r.top() + r.height() * (1.0 - m_share);
    const QRectF top(r.left(), r.top(), r.width(), split - r.top() - 2), bottom(r.left(), split, r.width(), r.bottom() - split);

    // levels
    p->setRenderHint(QPainter::Antialiasing, false);
    const qreal range = m_top - m_floor;
    for (int db = int(std::ceil(m_floor / 10.0)) * 10; db < m_top; db += 10) {
        const qreal y = top.bottom() - (db - m_floor) / range * top.height();
        p->setPen(QPen(m_grid, 1));
        p->drawLine(QPointF(top.left(), y), QPointF(top.right(), y));
        p->setPen(m_text);
        if (y > top.top() + 4)
            p->drawText(QRectF(0, y - 7, 30, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(db));
    }
    if (m_span > 0) {
        // frequencies: a round step, about one label every 90 pixels
        const qreal raw = m_span / std::max(2.0, r.width() / 90.0);
        const qreal decade = std::pow(10.0, std::floor(std::log10(raw)));
        const qreal step = raw / decade < 2 ? 2 * decade : raw / decade < 5 ? 5 * decade : 10 * decade;
        const int decimals = step >= 1e6 ? 0 : step >= 1e5 ? 1 : step >= 1e4 ? 2 : 3;
        // round numbers on the air, not at the radio
        const qreal origin = m_oscillator <= 0 ? 0.0 : std::fmod(m_oscillator, step) * (m_below ? 1.0 : -1.0);
        for (qreal hz = std::ceil((m_centre - m_span / 2 - origin) / step) * step + origin; hz <= m_centre + m_span / 2; hz += step) {
            const qreal x = toX(hz);
            p->setPen(QPen(m_grid, 1));
            p->drawLine(QPointF(x, top.top()), QPointF(x, top.bottom()));
            p->setPen(m_text);
            const qreal lx = std::clamp(x - 45, r.left(), r.right() - 90);
            const auto al = lx > x - 45 ? Qt::AlignLeft : lx < x - 45 ? Qt::AlignRight : Qt::AlignHCenter;
            p->drawText(QRectF(lx, r.bottom() + 3, 90, 14), int(al | Qt::AlignVCenter), label(hz, decimals));
        }
    }
    if (!m_waterfall.isNull()) {
        // newest line first: two pieces of the circular picture
        const qreal h = bottom.height() / kLines;
        const int first = kLines - m_line;
        p->setRenderHint(QPainter::SmoothPixmapTransform, true);
        p->drawImage(QRectF(bottom.left(), bottom.top(), bottom.width(), first * h), m_waterfall,
                     QRectF(0, m_line, m_waterfall.width(), first));
        if (m_line > 0)
            p->drawImage(QRectF(bottom.left(), bottom.top() + first * h, bottom.width(), m_line * h), m_waterfall,
                         QRectF(0, 0, m_waterfall.width(), m_line));
    }
    if (m_span <= 0)
        return;

    // the channel being received
    if (m_signal > 0) {
        const qreal width = m_occupied > 0 ? m_occupied : m_span * 0.02, at = m_signal + (m_occupied > 0 ? m_offset : 0.0);
        const qreal x0 = std::max(toX(at - width / 2), r.left()), x1 = std::min(toX(at + width / 2), r.right());
        if (x1 > x0) {
            QColor c = m_locked ? m_good : m_mark;
            c.setAlpha(38);
            p->fillRect(QRectF(x0, top.top(), x1 - x0, top.height()), c);
            c.setAlpha(200);
            p->setPen(QPen(c, 1));
            const qreal x = toX(m_signal);
            p->drawLine(QPointF(x, top.top()), QPointF(x, bottom.bottom()));
        }
    }
    p->setRenderHint(QPainter::Antialiasing, true);
    const int n = int(m_values.size());
    if (n > 1) {
        QPainterPath path;
        for (int i = 0; i < n; i++) {
            const QPointF at(top.left() + top.width() * i / qreal(n - 1),
                             top.bottom() - std::clamp((m_values[i] - m_floor) / range, 0.0, 1.0) * top.height());
            i == 0 ? path.moveTo(at) : path.lineTo(at);
        }
        QPainterPath fill = path;
        fill.lineTo(top.bottomRight());
        fill.lineTo(top.bottomLeft());
        fill.closeSubpath();
        QColor c = m_trace;
        c.setAlpha(36);
        p->fillPath(fill, c);
        p->setPen(QPen(m_trace, 1.2));
        p->drawPath(path);
    }
    // other carriers: symbol rate, or width, above each one
    for (const QVariant& v : std::as_const(m_carriers)) {
        const QVariantMap c = v.toMap();
        const qreal hz = c.value("hz").toDouble(), sr = c.value("symbolRate").toDouble();
        const qreal x = toX(hz);
        if (x < r.left() + 10 || x > r.right() - 10 || sr <= 0)
            continue;
        const bool selected = c.value("selected").toBool();
        p->setPen(selected ? (m_locked ? m_good : m_mark) : m_text);
        const QString text = sr >= 999.5e3 ? QString::number(sr / 1e6, 'f', 1) + "M" : QString::number(sr / 1e3, 'f', 0) + "k";
        p->drawText(QRectF(x - 30, top.top(), 60, 12), Qt::AlignCenter, text);
    }
    if (m_hover >= 0) {
        p->setPen(QPen(m_text, 1, Qt::DotLine));
        p->drawLine(QPointF(m_hover, top.top()), QPointF(m_hover, bottom.bottom()));
        const QString text = label(toHz(m_hover), 3) + " MHz";
        const qreal w = p->fontMetrics().horizontalAdvance(text) + 10;
        const QRectF box(std::min(m_hover + 6, r.right() - w), top.top() + 14, w, 15);
        p->fillRect(box, QColor(10, 12, 16, 210));
        p->setPen(m_text.lighter(140));
        p->drawText(box, Qt::AlignCenter, text);
    }
}

void RxSpectrumItem::mousePressEvent(QMouseEvent* e)
{
    if (m_span > 0 && plot().contains(e->position()))
        emit clicked(toHz(e->position().x()));
}

void RxSpectrumItem::hoverMoveEvent(QHoverEvent* e)
{
    m_hover = plot().contains(e->position()) && m_span > 0 ? e->position().x() : -1;
    update();
}

void RxSpectrumItem::hoverLeaveEvent(QHoverEvent*)
{
    m_hover = -1;
    update();
}

// --------------------------------------------------------------- constellation

ConstellationItem::ConstellationItem(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    connect(this, &ConstellationItem::changed, this, [this] { update(); });
}

void ConstellationItem::paint(QPainter* p)
{
    if (m_trace) {
        // x: -1..1; levels: synchronisation about -0.4, black 0, white 1
        const auto toY = [&](qreal v) { return height() * (1.12 - std::clamp(v, -0.5, 1.2)) / 1.62; };
        p->setPen(QPen(m_grid, 1));
        for (qreal v : { 0.0, 1.0 })
            p->drawLine(QPointF(0, toY(v)), QPointF(width(), toY(v)));
        if (m_points.size() < 2)
            return;
        QPolygonF line;
        line.reserve(m_points.size());
        for (const QPointF& at : std::as_const(m_points))
            line << QPointF((at.x() + 1.0) / 2.0 * width(), toY(at.y()));
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setPen(QPen(m_color, 1));
        p->drawPolyline(line);
        return;
    }
    const qreal side = std::min(width(), height());
    const QPointF centre(width() / 2, height() / 2);
    const qreal scale = side / 2 / 1.7; // unit mean power, room for 32APSK and noise
    p->setPen(QPen(m_grid, 1));
    p->drawLine(QPointF(centre.x() - side / 2, centre.y()), QPointF(centre.x() + side / 2, centre.y()));
    p->drawLine(QPointF(centre.x(), centre.y() - side / 2), QPointF(centre.x(), centre.y() + side / 2));
    p->setRenderHint(QPainter::Antialiasing, true);
    p->drawEllipse(centre, scale, scale);
    QColor c = m_color;
    c.setAlpha(150);
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    const int n = int(m_points.size()), from = std::max(0, n - 1200);
    for (int i = from; i < n; i++) {
        const QPointF at = centre + QPointF(m_points[i].x() * scale, -m_points[i].y() * scale);
        if (std::fabs(at.x() - centre.x()) < side / 2 && std::fabs(at.y() - centre.y()) < side / 2)
            p->drawRect(QRectF(at.x() - 1, at.y() - 1, 2, 2));
    }
}

} // namespace sdr4atv
