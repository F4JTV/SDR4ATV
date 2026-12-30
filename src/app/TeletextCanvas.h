// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../teletext/TeletextPage.h"

#include <QColor>
#include <QFont>
#include <QQuickPaintedItem>
#include <QTimer>

namespace sdr4atv {

// Draws teletext pages as a level 1 television shows them: 25 rows of 40
// characters, colours, block graphics, double height, flash. Used for the
// page being edited and for the ones received.
class TeletextCanvas : public QQuickPaintedItem
{
    Q_OBJECT
    // The codes, invisible on a television, as small marks
    Q_PROPERTY(bool showCodes MEMBER m_showCodes NOTIFY optionsChanged)
    Q_PROPERTY(bool reveal MEMBER m_reveal NOTIFY optionsChanged)
    // Character grid inside the item: whole pixels, so that the block
    // graphics join
    Q_PROPERTY(int cellWidth READ cellWidth NOTIFY gridChanged)
    Q_PROPERTY(int cellHeight READ cellHeight NOTIFY gridChanged)
    Q_PROPERTY(int originX READ originX NOTIFY gridChanged)
    Q_PROPERTY(int originY READ originY NOTIFY gridChanged)

public:
    explicit TeletextCanvas(QQuickItem* parent = nullptr);

    int cellWidth() const { return m_cw; }
    int cellHeight() const { return m_ch; }
    int originX() const { return m_x0; }
    int originY() const { return m_y0; }

signals:
    void optionsChanged();
    void gridChanged();

protected:
    enum class Show {
        Page,  // the page hides the picture
        Mix,   // its text over the picture
        Boxes, // subtitles, newsflash: only what is boxed
    };
    void geometryChange(const QRectF& now, const QRectF& before) override;
    void paintRow(QPainter* p, int row, const TeletextPage::Row& text, int charset, Show show);
    void paintPage(QPainter* p, const TeletextPage& page, const TeletextPage::Row& header, Show show,
                   bool headerOnly = false);

    bool m_showCodes = true;
    bool m_reveal = true;
    double m_widest = 0.68; // cell width / height at most
    QColor m_picture{ 38, 46, 58 }; // stands for the programme in the editor

private:
    void updateGrid();

    QFont m_font;
    QTimer m_tick; // flash and clock
    bool m_flashOn = true;
    int m_cw = 12, m_ch = 20, m_x0 = 0, m_y0 = 0;
};

} // namespace sdr4atv
