// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextReader.h"
#include "../rx/TsInspector.h"

#include <QPainter>

#include <algorithm>
#include <cstdio>

namespace sdr4atv {

namespace {

QString shown(int number) { return QString::number(number, 16); } // 0x100 -> "100"

int fromShown(const QString& text) // 0 = not a page number
{
    const int n = text.toInt();
    return n >= 100 && n <= 899 ? text.toInt(nullptr, 16) : 0;
}

} // namespace

TeletextReader::TeletextReader(TeletextDecoder& decoder, QObject* parent) : QObject(parent), m_decoder(decoder)
{
    m_timer.setInterval(40);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
    m_typing.setSingleShot(true);
    m_typing.setInterval(4000);
    connect(&m_typing, &QTimer::timeout, this, [this] { // given up
        m_typed.clear();
        emit pageChanged();
    });
}

void TeletextReader::setOpen(bool open)
{
    if (open == m_open)
        return;
    m_open = open;
    m_typed.clear();
    if (open) {
        m_timer.start();
        if (m_number == 0)
            index();
        refresh(true);
    } else {
        m_timer.stop();
    }
    emit openChanged();
}

void TeletextReader::setMix(bool mix)
{
    if (mix == m_mix)
        return;
    m_mix = mix;
    emit pageChanged();
}

void TeletextReader::setReveal(bool reveal)
{
    if (reveal == m_reveal)
        return;
    m_reveal = reveal;
    emit pageChanged();
}

QString TeletextReader::numberText() const
{
    return m_typed.isEmpty() ? shown(m_number) : m_typed.leftJustified(3, QLatin1Char('-'));
}

QStringList TeletextReader::links() const
{
    QStringList out;
    for (size_t i = 0; i < 4; i++)
        out << (m_havePage && m_page.links[i] ? shown(m_page.links[i]) : QString());
    return out;
}

void TeletextReader::digit(int d)
{
    if (d < 0 || d > 9 || (m_typed.isEmpty() && (d < 1 || d > 8)))
        return;
    m_typed += QChar('0' + d);
    m_typing.start();
    if (m_typed.size() == 3) {
        const int number = fromShown(m_typed);
        m_typed.clear();
        m_typing.stop();
        go(number);
    }
    emit pageChanged();
}

void TeletextReader::openPage(const QString& number)
{
    if (const int n = fromShown(number))
        go(n);
}

void TeletextReader::index()
{
    const int link = m_havePage ? m_page.links[5] : 0;
    const std::vector<int> all = m_decoder.pages();
    const int announced = m_startPage ? m_startPage : m_decoder.initialPage();
    go(link && link != m_number ? link : announced ? announced : all.empty() ? 0x100 : all.front());
}

void TeletextReader::step(int direction)
{
    const std::vector<int> all = m_decoder.pages();
    if (all.empty())
        return;
    if (direction > 0) {
        const auto it = std::upper_bound(all.begin(), all.end(), m_number);
        go(it == all.end() ? all.front() : *it);
    } else {
        const auto it = std::lower_bound(all.begin(), all.end(), m_number);
        go(it == all.begin() ? all.back() : *std::prev(it));
    }
}

void TeletextReader::stepSubpage(int direction)
{
    const std::vector<int> subs = m_decoder.subpages(m_number);
    if (subs.size() < 2)
        return;
    const int n = int(subs.size());
    m_subpage = subs[size_t((m_subpageIndex + direction % n + n) % n)];
    m_reveal = false;
    refresh(true);
}

void TeletextReader::follow()
{
    m_subpage = -1;
    refresh(true);
}

void TeletextReader::go(int number)
{
    m_typed.clear();
    m_typing.stop();
    m_number = number;
    m_subpage = -1;
    m_reveal = false;
    refresh(true);
}

QString TeletextReader::numberAt(int row, int column) const
{
    if (!m_havePage || row < 1 || row >= TeletextPage::kRows || column < 0 || column >= TeletextPage::kCols)
        return {};
    // the lower half of double height characters belongs to the row above
    if (row > 1 && teletextRowHasDoubleHeight(m_page.text[size_t(row - 1)], row - 1))
        row--;
    const auto cells = decodeTeletextRow(m_page.text[size_t(row)], row);
    const auto digit = [&](int i) {
        const TeletextCell& c = cells[size_t(i)];
        return !c.mosaic && !c.control && !c.conceal && c.code >= '0' && c.code <= '9';
    };
    if (!digit(column))
        return {};
    int from = column, to = column;
    while (from > 0 && digit(from - 1))
        from--;
    while (to < TeletextPage::kCols - 1 && digit(to + 1))
        to++;
    if (to - from != 2)
        return {};
    QString text;
    for (int i = from; i <= to; i++)
        text += QChar(cells[size_t(i)].code);
    return fromShown(text) ? text : QString();
}

void TeletextReader::update(const TsProgram* program)
{
    const TsStreamInfo* s = program ? program->first(TsStreamInfo::Kind::Teletext) : nullptr;
    QStringList subtitles;
    if (s)
        for (int p : s->subtitlePages)
            subtitles << QString::number(p);
    const int count = int(m_decoder.pages().size());
    m_startPage = s ? fromShown(QString::number(s->teletextPage)) : 0;
    if (bool(s) == m_available && count == m_pageCount && subtitles == m_subtitles)
        return;
    m_available = s;
    m_pageCount = count;
    m_subtitles = subtitles;
    emit streamChanged();
}

void TeletextReader::refresh(bool force)
{
    const unsigned now = m_decoder.changes();
    if (now == m_seen && !force)
        return;
    m_seen = now;
    TeletextPage page;
    const bool have = m_decoder.page(m_number, m_subpage, page);
    const std::vector<int> subs = m_decoder.subpages(m_number);
    m_subpageCount = int(subs.size());
    m_subpageIndex = have ? int(std::find(subs.begin(), subs.end(), page.subpage) - subs.begin()) : 0;
    m_havePage = have;
    m_page = have ? page : TeletextPage();
    m_hidden = false;
    for (int r = 1; r < TeletextPage::kRows && have; r++)
        for (const TeletextCell& c : decodeTeletextRow(m_page.text[size_t(r)], r))
            m_hidden = m_hidden || (c.conceal && !c.control && c.code != 0x20);
    emit pageChanged();
}

// Row 0 as a television writes it: the page asked for, then the header of the
// page, or of the pages going by until it comes, with the clock running
TeletextPage::Row TeletextReader::header() const
{
    TeletextPage::Row row = m_decoder.header();
    if (m_havePage) {
        const TeletextPage::Row clock = row;
        row = m_page.text[0];
        std::copy(clock.begin() + 32, clock.end(), row.begin() + 32);
        if (m_page.suppressHeader)
            row.fill(0x20);
    }
    std::fill_n(row.begin(), 8, uint8_t(0x20));
    const QByteArray number = numberText().toLatin1();
    row[0] = m_havePage && !typing() ? tt::AlphaWhite : tt::AlphaGreen;
    row[1] = 'P';
    std::copy_n(number.begin(), std::min<qsizetype>(3, number.size()), row.begin() + 2);
    row[6] = tt::AlphaWhite;
    return row;
}

// ---------------------------------------------------------------------------

TeletextReaderView::TeletextReaderView(QQuickItem* parent) : TeletextCanvas(parent)
{
    setFillColor(Qt::transparent);
    m_picture = Qt::transparent;
    m_widest = 0.84; // the whole of a 4:3 screen
    m_showCodes = false;
    m_reveal = false;
}

void TeletextReaderView::setReader(TeletextReader* r)
{
    if (r == m_reader)
        return;
    if (m_reader)
        disconnect(m_reader, nullptr, this, nullptr);
    m_reader = r;
    if (r)
        connect(r, &TeletextReader::pageChanged, this, [this] { update(); });
    emit readerChanged();
    update();
}

void TeletextReaderView::paint(QPainter* p)
{
    if (!m_reader)
        return;
    m_reveal = m_reader->reveal();
    const TeletextPage& page = m_reader->page();
    const bool boxes = !m_reader->waiting() && (page.subtitle || page.newsflash);
    const Show show = boxes ? Show::Boxes : m_reader->mix() ? Show::Mix : Show::Page;
    if (show == Show::Page)
        p->fillRect(boundingRect(), Qt::black);
    TeletextPage::Row header = m_reader->header();
    if (boxes && m_reader->typing()) { // the number being typed, in a box
        std::fill(header.begin() + 6, header.end(), uint8_t(0x20));
        std::copy_backward(header.begin(), header.begin() + 6, header.begin() + 8);
        header[0] = header[1] = tt::StartBox;
        header[8] = header[9] = tt::EndBox;
    }
    paintPage(p, page, header, show, page.inhibitDisplay);
}

} // namespace sdr4atv
