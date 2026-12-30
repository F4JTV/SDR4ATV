// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QQuickPaintedItem>
#include <QVariantList>

namespace sdr4atv {

// Spectrum and waterfall of the received samples. The carriers found by the
// receiver are marked; a click tells the frequency under the pointer.
class RxSpectrumItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QList<qreal> values READ values WRITE setValues NOTIFY valuesChanged) // dB, lowest frequency first
    Q_PROPERTY(qreal centreHz MEMBER m_centre WRITE setCentreHz NOTIFY viewChanged)   // at the radio
    Q_PROPERTY(qreal spanHz MEMBER m_span WRITE setSpanHz NOTIFY viewChanged)
    Q_PROPERTY(qreal signalHz MEMBER m_signal NOTIFY viewChanged)     // where the receiver looks
    Q_PROPERTY(qreal offsetHz MEMBER m_offset NOTIFY viewChanged)     // of the signal being received, from there
    Q_PROPERTY(qreal occupiedHz MEMBER m_occupied NOTIFY viewChanged) // of the signal being received
    Q_PROPERTY(bool locked MEMBER m_locked NOTIFY viewChanged)
    Q_PROPERTY(QVariantList carriers MEMBER m_carriers NOTIFY viewChanged)
    Q_PROPERTY(qreal oscillatorHz MEMBER m_oscillator NOTIFY viewChanged) // converter: labels on the air
    Q_PROPERTY(bool below MEMBER m_below NOTIFY viewChanged)              // received below the oscillator
    Q_PROPERTY(QColor traceColor MEMBER m_trace NOTIFY viewChanged)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY viewChanged)
    Q_PROPERTY(QColor textColor MEMBER m_text NOTIFY viewChanged)
    Q_PROPERTY(QColor markColor MEMBER m_mark NOTIFY viewChanged)
    Q_PROPERTY(QColor goodColor MEMBER m_good NOTIFY viewChanged)
    Q_PROPERTY(qreal waterfallShare MEMBER m_share NOTIFY viewChanged)
public:
    explicit RxSpectrumItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;

    QList<qreal> values() const { return m_values; }
    void setValues(const QList<qreal>& v);
    void setCentreHz(qreal hz);
    void setSpanHz(qreal hz);

signals:
    void valuesChanged();
    void viewChanged();
    void clicked(qreal hz); // at the radio

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    QRectF plot() const;
    qreal toHz(qreal x) const;
    qreal toX(qreal hz) const;
    QString label(qreal hz, int decimals) const;
    void addLine();

    QList<qreal> m_values;
    QImage m_waterfall; // one line per spectrum, the newest at m_line
    int m_line = 0;
    qreal m_centre = 0, m_span = 0, m_signal = 0, m_offset = 0, m_occupied = 0, m_oscillator = 0;
    bool m_locked = false, m_below = false;
    QVariantList m_carriers;
    qreal m_floor = -90, m_top = -20; // display range, smoothed
    qreal m_hover = -1;
    qreal m_share = 0.45;
    QColor m_trace = QColor(79, 195, 247), m_grid = QColor(39, 44, 53), m_text = QColor(139, 146, 158);
    QColor m_mark = QColor(255, 176, 32), m_good = QColor(48, 209, 88);
};

// Recent symbols after carrier recovery; analogue: the level along one line of
// the picture.
class ConstellationItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QList<QPointF> points MEMBER m_points NOTIFY changed)
    Q_PROPERTY(bool trace MEMBER m_trace NOTIFY changed)
    Q_PROPERTY(QColor pointColor MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY changed)
public:
    explicit ConstellationItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;

signals:
    void changed();

private:
    QList<QPointF> m_points;
    bool m_trace = false;
    QColor m_color = QColor(79, 195, 247), m_grid = QColor(39, 44, 53);
};

} // namespace sdr4atv
