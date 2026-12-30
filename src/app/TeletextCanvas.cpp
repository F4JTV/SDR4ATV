// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextCanvas.h"

#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainter>

#include <algorithm>

namespace sdr4atv {

namespace {
const QColor kColours[8] = { QColor(0, 0, 0),     QColor(255, 0, 0),   QColor(0, 255, 0),   QColor(255, 255, 0),
                             QColor(0, 0, 255),   QColor(255, 0, 255), QColor(0, 255, 255), QColor(255, 255, 255) };

// Mark of a code, for "show the codes"
const char* codeMark(uint8_t c)
{
    switch (c) {
    case tt::Flash: return "F";
    case tt::Steady: return "S";
    case tt::EndBox: return "]";
    case tt::StartBox: return "[";
    case tt::NormalSize: return "n";
    case tt::DoubleHeight: return "D";
    case tt::DoubleWidth: return "W";
    case tt::DoubleSize: return "X";
    case tt::Conceal: return "?";
    case tt::ContiguousMosaics: return "J";
    case tt::SeparatedMosaics: return ":";
    case tt::BlackBackground: return "b";
    case tt::NewBackground: return "B";
    case tt::HoldMosaics: return "H";
    case tt::ReleaseMosaics: return "R";
    default: return "";
    }
}
} // namespace

TeletextCanvas::TeletextCanvas(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
#if defined(Q_OS_WIN)
    m_font = QFont(QStringLiteral("Consolas")); // the system fixed font is a thin Courier New
#else
    m_font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (!QFontInfo(m_font).fixedPitch()) // not set up on this desktop
        m_font.setFamily(QStringLiteral("DejaVu Sans Mono"));
#endif
    m_font.setStyleHint(QFont::Monospace);
    m_font.setBold(true);
    m_tick.setInterval(500);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_flashOn = !m_flashOn;
        update();
    });
    connect(this, &QQuickItem::visibleChanged, this, [this] {
        if (isVisible())
            m_tick.start();
        else
            m_tick.stop();
    });
    connect(this, &TeletextCanvas::optionsChanged, this, [this] { update(); });
    m_tick.start();
}

void TeletextCanvas::geometryChange(const QRectF& now, const QRectF& before)
{
    QQuickPaintedItem::geometryChange(now, before);
    updateGrid();
}

void TeletextCanvas::updateGrid()
{
    const int ch = std::max(6, std::min(int(height() / 25), int(width() / 40 * 1.9)));
    const int cw = std::max(4, std::min(int(width() / 40), int(ch * m_widest)));
    const int x0 = std::max(0, int(width() - cw * 40) / 2);
    const int y0 = std::max(0, int(height() - ch * 25) / 2);
    if (cw == m_cw && ch == m_ch && x0 == m_x0 && y0 == m_y0)
        return;
    m_cw = cw;
    m_ch = ch;
    m_x0 = x0;
    m_y0 = y0;
    emit gridChanged();
}

void TeletextCanvas::paintRow(QPainter* p, int row, const TeletextPage::Row& text, int charset, Show show)
{
    const auto cells = decodeTeletextRow(text, row);
    const bool tall = teletextRowHasDoubleHeight(text, row);
    const int y = m_y0 + row * m_ch;
    auto background = [&](const TeletextCell& c) { return show != Show::Page && !c.boxed ? m_picture : kColours[c.bg]; };

    // backgrounds first, in runs; the row hidden by double height shows them too
    p->setRenderHint(QPainter::Antialiasing, false);
    for (size_t i = 0; i < cells.size();) {
        size_t e = i + 1;
        while (e < cells.size() && background(cells[e]) == background(cells[i]))
            e++;
        if (background(cells[i]).alpha() > 0)
            p->fillRect(QRect(m_x0 + int(i) * m_cw, y, int(e - i) * m_cw, m_ch * (tall ? 2 : 1)), background(cells[i]));
        i = e;
    }

    const QFontMetricsF fm(m_font);
    const qreal advance = std::max<qreal>(1.0, fm.horizontalAdvance(QLatin1Char('M')));
    for (size_t i = 0; i < cells.size(); i++) {
        const TeletextCell& c = cells[i];
        const int x = m_x0 + int(i) * m_cw;
        const int h = m_ch * (c.doubleHeight ? 2 : 1);
        const bool hidden = (c.flash && !m_flashOn) || (c.conceal && !m_reveal) || (show == Show::Boxes && !c.boxed);
        if (c.mosaic && c.code != 0x20 && !hidden) {
            const int xs[3] = { 0, m_cw / 2, m_cw };
            const int ys[4] = { 0, h / 3, h - h / 3, h };
            static const uint8_t bits[3][2] = { { 0x01, 0x02 }, { 0x04, 0x08 }, { 0x10, 0x40 } };
            const int gap = c.separated ? std::max(1, m_cw / 7) : 0;
            for (int r = 0; r < 3; r++)
                for (int k = 0; k < 2; k++)
                    if (c.code & bits[r][k])
                        p->fillRect(QRect(x + xs[k] + gap, y + ys[r] + gap, xs[k + 1] - xs[k] - gap,
                                          ys[r + 1] - ys[r] - gap),
                                    kColours[c.fg]);
        } else if (!c.mosaic && !c.control && c.code != 0x20 && !hidden) {
            const char32_t u = teletextToUnicode(c.code, charset);
            if (u == 0x25A0) {
                p->fillRect(QRect(x, y + h / 10, m_cw, h - h / 5), kColours[c.fg]);
                continue;
            }
            p->save();
            p->setRenderHint(QPainter::Antialiasing, true);
            p->setRenderHint(QPainter::TextAntialiasing, true);
            p->translate(x, y);
            p->scale(m_cw / advance, c.doubleHeight ? 2.0 : 1.0);
            const QPointF at(0, (m_ch - fm.height()) / 2 + fm.ascent());
            const QString letter = QString::fromUcs4(&u, 1);
            if (show == Show::Mix && !c.boxed) { // readable over any picture
                p->setPen(QColor(0, 0, 0, 200));
                for (const QPointF& d : { QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1) })
                    p->drawText(at + d * std::max(1.0, m_ch / 18.0), letter);
            }
            p->setPen(kColours[c.fg]);
            p->drawText(at, letter);
            p->restore();
        }
        if (c.control && m_showCodes && row > 0) {
            const uint8_t code = text[i] & 0x7F;
            const QColor bg = background(c);
            const QColor ink = qGray(bg.rgb()) > 110 ? QColor(0, 0, 0, 150) : QColor(255, 255, 255, 120);
            const int s = std::max(3, m_cw / 2);
            const QRect mark(x + (m_cw - s) / 2, y + (m_ch - s) / 2, s, s);
            if (code < 0x08 || (code >= 0x10 && code < 0x18)) {
                // colour: a disc for text, a square for graphics
                p->setRenderHint(QPainter::Antialiasing, true);
                p->setPen(QPen(ink, 1));
                p->setBrush(kColours[code & 7]);
                if (code < 0x08)
                    p->drawEllipse(QRectF(mark).adjusted(0.5, 0.5, -0.5, -0.5));
                else
                    p->drawRect(QRectF(mark).adjusted(0.5, 0.5, -0.5, -0.5));
                p->setBrush(Qt::NoBrush);
                p->setRenderHint(QPainter::Antialiasing, false);
            } else {
                QFont f = m_font;
                f.setPixelSize(std::max(6, m_ch / 2));
                const QFont was = p->font();
                p->setFont(f);
                p->setPen(ink);
                p->drawText(QRect(x - 2, y, m_cw + 4, m_ch), Qt::AlignCenter, QLatin1String(codeMark(code)));
                p->setFont(was);
            }
        }
    }
}

void TeletextCanvas::paintPage(QPainter* p, const TeletextPage& page, const TeletextPage::Row& header, Show show,
                               bool headerOnly)
{
    m_font.setPixelSize(std::max(5, int(m_ch * 0.82)));
    p->setFont(m_font);
    paintRow(p, 0, header, page.charset, show);
    for (int r = 1; r < TeletextPage::kRows && !headerOnly; r++) {
        const auto& text = page.text[size_t(r)];
        paintRow(p, r, text, page.charset, show);
        if (teletextRowHasDoubleHeight(text, r))
            r++; // hidden by the double height characters
    }
}

} // namespace sdr4atv
