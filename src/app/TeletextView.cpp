// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextView.h"

#include <QPainter>

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace sdr4atv {

TeletextView::TeletextView(QQuickItem* parent) : TeletextCanvas(parent) { setOpaquePainting(true); }

void TeletextView::setEditor(TeletextEditor* e)
{
    if (e == m_editor)
        return;
    if (m_editor)
        disconnect(m_editor, nullptr, this, nullptr);
    m_editor = e;
    if (e)
        connect(e, &TeletextEditor::pageChanged, this, [this] { update(); });
    emit editorChanged();
    update();
}

void TeletextView::paint(QPainter* p)
{
    p->fillRect(boundingRect(), QColor(6, 8, 10));
    if (!m_editor)
        return;
    const TeletextPage& page = m_editor->currentPage();

    // Row 0: page number of the television, then the header sent
    TeletextPage::Row header;
    header.fill(0x20);
    if (!page.suppressHeader) {
        char number[8];
        std::snprintf(number, sizeof(number), "P%03X", unsigned(page.number));
        std::copy_n(number, 4, header.begin() + 2);
        const std::string h = teletextHeaderText(m_editor->label(), page.number, std::time(nullptr));
        std::copy_n(h.begin(), 32, header.begin() + 8);
    }
    paintPage(p, page, header, page.subtitle || page.newsflash ? Show::Boxes : Show::Page);
}

} // namespace sdr4atv
