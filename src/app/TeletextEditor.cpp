// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextEditor.h"
#include "AppPaths.h"
#include "SettingsStore.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QSaveFile>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace sdr4atv {

namespace {
constexpr int kLastRow = TeletextPage::kRows - 1;
constexpr int kCols = TeletextPage::kCols;
constexpr size_t kHistory = 200;
constexpr int kAutomatic[] = { 0x100, 0x101, 0x102, 0x888 };

QString storagePath() { return QDir(AppPaths::dataDir()).filePath("teletext.tti"); }

// Text of the alphanumeric positions, to choose a character set
std::u32string pageText(const TeletextPage& p)
{
    std::u32string s;
    for (int r = 1; r < TeletextPage::kRows; r++) {
        for (const TeletextCell& c : decodeTeletextRow(p.text[size_t(r)], r))
            if (!c.control && !c.mosaic)
                s += teletextToUnicode(c.code, p.charset);
    }
    return s;
}
} // namespace

TeletextEditor::TeletextEditor(SettingsStore* settings, QObject* parent) : QObject(parent), m_settings(settings)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(800);
    connect(&m_saveTimer, &QTimer::timeout, this, &TeletextEditor::save);
    load();
    rebuild(0x100, 0);
}

TeletextEditor::~TeletextEditor() { save(); }

bool TeletextEditor::automaticNumber(int number)
{
    return std::find(std::begin(kAutomatic), std::end(kAutomatic), number) != std::end(kAutomatic);
}

QString TeletextEditor::numberText(int number)
{
    return QString::number(number, 16).toUpper();
}

int TeletextEditor::parseNumber(const QString& s)
{
    bool ok = false;
    const int n = s.trimmed().toInt(&ok, 16);
    return ok && n >= 0x100 && n <= 0x8FE && (n & 0xFF) != 0xFF ? n : 0;
}

QStringList TeletextEditor::charsets()
{
    return { tr("English"), tr("French"), tr("Swedish, Finnish, Hungarian"), tr("Czech, Slovak"),
             tr("German"),  tr("Portuguese, Spanish"), tr("Italian") };
}

// ---------------------------------------------------------------------------
// storage

void TeletextEditor::load()
{
    const QStringList hidden = m_settings->s("ttHidden").split(',', Qt::SkipEmptyParts);
    for (const QString& h : hidden)
        if (const int n = parseNumber(h))
            m_hidden.push_back(n);
    QFile f(storagePath());
    if (f.open(QIODevice::ReadOnly))
        parseTti(f.readAll().toStdString(), m_custom);
    std::stable_sort(m_custom.begin(), m_custom.end());
}

void TeletextEditor::save()
{
    m_saveTimer.stop();
    if (!m_dirty)
        return;
    m_dirty = false;
    if (m_custom.empty()) {
        QFile::remove(storagePath());
        return;
    }
    QSaveFile f(storagePath());
    const QByteArray data = QByteArray::fromStdString(writeTti(m_custom));
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        say(tr("The pages could not be saved in %1").arg(QDir::toNativeSeparators(storagePath())));
}

// ---------------------------------------------------------------------------
// page list

void TeletextEditor::setInfo(const TeletextInfo& info)
{
    const TeletextInfo before = std::exchange(m_info, info);
    refreshCustom(before);
    const TeletextPage was = currentPage();
    rebuild(was.number, was.subpage);
}

// Pages that the user has changed: what they say about the transmission
void TeletextEditor::refreshCustom(const TeletextInfo& before)
{
    for (TeletextPage& p : m_custom) {
        if (refreshAutomaticLines(p, before, m_info)) {
            m_dirty = true;
            m_saveTimer.start();
        }
    }
}

void TeletextEditor::updateLabel()
{
    const QString own = m_settings->s("ttLabel").trimmed();
    const std::string label = (own.isEmpty() ? m_settings->s("serviceName") : own).toStdString();
    if (label == m_label)
        return;
    m_label = label;
    publish();
    emit pageChanged(); // the header row is shown in the editor
}

void TeletextEditor::rebuild(int number, int subpage)
{
    std::vector<TeletextPage> all = automaticTeletextPages(m_info, m_custom, m_hidden);
    all.insert(all.end(), m_custom.begin(), m_custom.end());
    std::stable_sort(all.begin(), all.end());
    if (all.empty()) { // everything removed: the index comes back
        m_hidden.erase(std::remove(m_hidden.begin(), m_hidden.end(), 0x100), m_hidden.end());
        all = automaticTeletextPages(m_info, m_custom, m_hidden);
    }
    m_all = std::move(all);
    // same page, else the closest one
    const auto same = [&](const TeletextPage& p) { return p.number == number && p.subpage == subpage; };
    auto it = std::find_if(m_all.begin(), m_all.end(), same);
    if (it == m_all.end())
        it = std::find_if(m_all.begin(), m_all.end(), [&](const TeletextPage& p) { return p.number >= number; });
    m_current = it == m_all.end() ? int(m_all.size()) - 1 : int(it - m_all.begin());
    publish();
    QStringList hidden;
    for (int n : m_hidden)
        hidden << numberText(n);
    m_settings->set("ttHidden", hidden.join(','));
    if (QVariantList list = pageList(); list != m_list) { // not at each typed character
        m_list = std::move(list);
        emit pagesChanged();
    }
    emit pageChanged();
}

void TeletextEditor::hide(int number)
{
    if (automaticNumber(number) && std::find(m_hidden.begin(), m_hidden.end(), number) == m_hidden.end())
        m_hidden.push_back(number);
}

void TeletextEditor::publish() { m_feed->set({ m_all, m_label }); }

QVariantList TeletextEditor::pageList() const
{
    QVariantList l;
    for (const TeletextPage& p : m_all) {
        QVariantMap m;
        m["number"] = numberText(p.number);
        m["subpage"] = p.subpage;
        m["label"] = p.subpage > 0 ? QString("%1/%2").arg(numberText(p.number)).arg(p.subpage) : numberText(p.number);
        m["description"] = QString::fromStdString(p.description);
        m["automatic"] = p.automatic;
        m["enabled"] = p.enabled;
        l << m;
    }
    return l;
}

QString TeletextEditor::summary() const
{
    QStringList l;
    for (const TeletextPage& p : m_all)
        if (p.enabled && !l.contains(numberText(p.number)))
            l << numberText(p.number);
    if (l.isEmpty())
        return tr("No page is sent");
    if (l.size() > 8)
        return tr("%1 pages: %2 … %3").arg(l.size()).arg(l.mid(0, 6).join(", "), l.last());
    return tr("Pages %1").arg(l.join(", "));
}

void TeletextEditor::setCurrent(int index)
{
    index = std::clamp(index, 0, int(m_all.size()) - 1);
    if (index == m_current)
        return;
    m_current = index;
    say({});
    emit pageChanged();
    emit cursorChanged();
}

QVariantMap TeletextEditor::page() const
{
    const TeletextPage& p = currentPage();
    QVariantMap m;
    m["number"] = numberText(p.number);
    m["subpage"] = p.subpage;
    m["subpages"] = int(std::count_if(m_all.begin(), m_all.end(),
                                      [&](const TeletextPage& q) { return q.number == p.number; }));
    m["description"] = QString::fromStdString(p.description);
    m["automatic"] = p.automatic;
    m["canRestore"] = !p.automatic && automaticNumber(p.number);
    m["follows"] = !p.automatic && hasAutomaticLines(p); // some lines still come from the settings
    m["enabled"] = p.enabled;
    m["subtitle"] = p.subtitle;
    m["newsflash"] = p.newsflash;
    m["charset"] = p.charset;
    m["cycleTime"] = p.cycleTime > 0 ? p.cycleTime : 8;
    QVariantList links;
    for (int l : p.links)
        links << (l ? numberText(l) : QString());
    m["links"] = links;
    return m;
}

void TeletextEditor::setOpen(bool open)
{
    if (open == m_open)
        return;
    m_open = open;
    if (!open)
        save();
    say({});
    emit openChanged();
}

QString TeletextEditor::freePageNumber() const
{
    for (int n = 200; n < 900; n++) {
        const int number = QString::number(n).toInt(nullptr, 16);
        if (std::none_of(m_all.begin(), m_all.end(), [&](const TeletextPage& p) { return p.number == number; }))
            return QString::number(n);
    }
    return {};
}

bool TeletextEditor::addPage(const QString& text)
{
    const int number = parseNumber(text);
    if (!number) {
        say(tr("Page numbers go from 100 to 899"));
        return false;
    }
    const auto it = std::find_if(m_all.begin(), m_all.end(), [&](const TeletextPage& p) { return p.number == number; });
    if (it != m_all.end()) {
        setCurrent(int(it - m_all.begin()));
        say(tr("Page %1 already exists").arg(numberText(number)));
        return false;
    }
    remember();
    const auto hidden = std::find(m_hidden.begin(), m_hidden.end(), number);
    if (hidden != m_hidden.end()) {
        m_hidden.erase(hidden); // an automatic page comes back
    } else {
        TeletextPage p;
        p.number = number;
        p.charset = currentPage().charset;
        if (m_settings->s("audioLanguage") == "fra")
            p.charset = 1;
        p.links[5] = 0x100;
        m_custom.push_back(p);
        std::stable_sort(m_custom.begin(), m_custom.end());
    }
    m_row = 1;
    m_col = 0;
    rebuild(number, 0);
    say({});
    emit cursorChanged();
    return true;
}

void TeletextEditor::addSubpage()
{
    const TeletextPage base = currentPage();
    int last = 0;
    for (const TeletextPage& p : m_all)
        if (p.number == base.number)
            last = std::max(last, p.subpage);
    if (last >= 79) {
        say(tr("A page has 79 subpages at most"));
        return;
    }
    edit([](TeletextPage& p) { // remembers, and makes the page ours
        if (p.subpage == 0)
            p.subpage = 1;
    });
    TeletextPage p = base;
    p.automatic = false;
    p.subpage = std::max(last, 1) + 1;
    m_custom.push_back(p);
    std::stable_sort(m_custom.begin(), m_custom.end());
    rebuild(p.number, p.subpage);
}

void TeletextEditor::removePage()
{
    remember();
    const TeletextPage p = currentPage();
    m_custom.erase(std::remove_if(m_custom.begin(), m_custom.end(),
                                  [&](const TeletextPage& q) { return q.number == p.number && q.subpage == p.subpage; }),
                   m_custom.end());
    std::vector<TeletextPage*> left;
    for (TeletextPage& q : m_custom)
        if (q.number == p.number)
            left.push_back(&q);
    if (left.size() == 1)
        left.front()->subpage = 0; // no longer a series of subpages
    if (left.empty())
        hide(p.number);
    rebuild(p.number, left.size() == 1 ? 0 : p.subpage);
    say(tr("Page %1 removed").arg(numberText(p.number)));
}

void TeletextEditor::restoreAutomatic()
{
    const int number = currentPage().number;
    if (currentPage().automatic || !automaticNumber(number))
        return;
    remember();
    m_custom.erase(std::remove_if(m_custom.begin(), m_custom.end(),
                                  [&](const TeletextPage& q) { return q.number == number; }),
                   m_custom.end());
    rebuild(number, 0);
    say(tr("Page %1 follows the settings again").arg(numberText(number)));
}

void TeletextEditor::setValue(const QString& name, const QVariant& value)
{
    const QVariantMap now = page();
    if (name == "number") {
        const int number = parseNumber(value.toString());
        const int old = currentPage().number, sub = currentPage().subpage;
        if (number == old)
            return;
        const bool taken = std::any_of(m_all.begin(), m_all.end(),
                                       [&](const TeletextPage& p) { return p.number == number; });
        if (!number || taken) {
            say(number ? tr("Page %1 already exists").arg(numberText(number)) : tr("Page numbers go from 100 to 899"));
            emit pageChanged(); // the field shows the current number again
            return;
        }
        edit([](TeletextPage&) {});
        for (TeletextPage& p : m_custom)
            if (p.number == old)
                p.number = number; // all the subpages
        hide(old); // renamed, not copied
        std::stable_sort(m_custom.begin(), m_custom.end());
        rebuild(number, sub);
        return;
    }
    if (name.startsWith("link")) {
        const int i = name.mid(4).toInt();
        const int link = parseNumber(value.toString());
        if (i < 0 || i > 5 || link == currentPage().links[size_t(i)]) {
            emit pageChanged();
            return;
        }
        if (!link && !value.toString().trimmed().isEmpty()) {
            say(tr("Page numbers go from 100 to 899"));
            emit pageChanged();
            return;
        }
        edit([&](TeletextPage& p) { p.links[size_t(i)] = link; });
        return;
    }
    if (now.value(name) == value)
        return;
    edit([&](TeletextPage& p) {
        if (name == "description") {
            p.description = value.toString().toStdString();
        } else if (name == "enabled") {
            p.enabled = value.toBool();
        } else if (name == "subtitle") {
            p.subtitle = p.suppressHeader = value.toBool();
        } else if (name == "newsflash") {
            p.newsflash = p.suppressHeader = value.toBool();
        } else if (name == "cycleTime") {
            p.cycleTime = std::clamp(value.toInt(), 1, 999);
            p.cycleCounts = false;
        } else if (name == "charset") {
            setCharset(p, std::clamp(value.toInt(), 0, kTeletextCharsets - 1));
        }
    });
}

bool TeletextEditor::importFile(const QUrl& url)
{
    QFile f(url.isLocalFile() ? url.toLocalFile() : url.toString());
    if (!f.open(QIODevice::ReadOnly)) {
        say(tr("Cannot open the file: %1").arg(f.errorString()));
        return false;
    }
    std::vector<TeletextPage> pages;
    parseTti(f.read(8 * 1024 * 1024).toStdString(), pages);
    if (pages.empty()) {
        say(tr("No teletext page in this file (.tti format expected)"));
        return false;
    }
    remember();
    std::vector<int> numbers;
    for (const TeletextPage& p : pages)
        if (std::find(numbers.begin(), numbers.end(), p.number) == numbers.end())
            numbers.push_back(p.number);
    m_custom.erase(std::remove_if(m_custom.begin(), m_custom.end(),
                                  [&](const TeletextPage& p) {
                                      return std::find(numbers.begin(), numbers.end(), p.number) != numbers.end();
                                  }),
                   m_custom.end());
    m_custom.insert(m_custom.end(), pages.begin(), pages.end());
    std::stable_sort(m_custom.begin(), m_custom.end());
    rebuild(pages.front().number, pages.front().subpage);
    say(tr("%n page(s) imported", nullptr, int(numbers.size())));
    return true;
}

bool TeletextEditor::exportFile(const QUrl& url)
{
    QFile f(url.isLocalFile() ? url.toLocalFile() : url.toString());
    const QByteArray data = QByteArray::fromStdString(writeTti(m_all));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(data) != data.size() || !f.flush()) {
        say(tr("Cannot write the file: %1").arg(f.errorString()));
        return false;
    }
    say(tr("%n page(s) exported", nullptr, int(m_all.size())));
    return true;
}

// ---------------------------------------------------------------------------
// history

TeletextEditor::State TeletextEditor::state() const
{
    return { m_custom, m_hidden, currentPage().number, currentPage().subpage, m_row, m_col };
}

void TeletextEditor::remember()
{
    m_undo.push_back(state());
    if (m_undo.size() > kHistory)
        m_undo.erase(m_undo.begin());
    m_redo.clear();
    m_dirty = true;
    m_saveTimer.start();
    emit historyChanged();
}

void TeletextEditor::restore(const State& s)
{
    m_custom = s.custom;
    m_hidden = s.hidden;
    m_row = s.row;
    m_col = s.col;
    m_dirty = true;
    m_saveTimer.start();
    refreshCustom(m_info); // the mode may have changed since
    rebuild(s.number, s.subpage);
    say({});
    emit cursorChanged();
    emit historyChanged();
}

void TeletextEditor::undo()
{
    if (m_undo.empty())
        return;
    const State s = m_undo.back();
    m_undo.pop_back();
    m_redo.push_back(state());
    restore(s);
}

void TeletextEditor::redo()
{
    if (m_redo.empty())
        return;
    const State s = m_redo.back();
    m_redo.pop_back();
    m_undo.push_back(state());
    restore(s);
}

void TeletextEditor::edit(const std::function<void(TeletextPage&)>& change)
{
    remember();
    TeletextPage p = currentPage();
    const int number = p.number, subpage = p.subpage;
    const bool automatic = std::exchange(p.automatic, false);
    change(p);
    if (!automatic)
        say({});
    else if (hasAutomaticLines(p))
        say(tr("Page %1 is now yours; its lines about the transmission still follow the settings").arg(numberText(number)));
    else
        say(tr("Page %1 is now yours and no longer follows the settings").arg(numberText(number)));
    m_custom.erase(std::remove_if(m_custom.begin(), m_custom.end(),
                                  [&](const TeletextPage& q) { return q.number == number && q.subpage == subpage; }),
                   m_custom.end());
    m_custom.push_back(p);
    std::stable_sort(m_custom.begin(), m_custom.end());
    rebuild(p.number, p.subpage);
}

void TeletextEditor::say(const QString& message)
{
    if (message == m_message)
        return;
    m_message = message;
    emit messageChanged();
}

// ---------------------------------------------------------------------------
// text

QString TeletextEditor::cursorInfo() const
{
    const auto cells = decodeTeletextRow(currentPage().text[size_t(m_row)], m_row);
    const TeletextCell& c = cells[size_t(m_col)];
    static const char* const colours[] = { QT_TR_NOOP("black"), QT_TR_NOOP("red"), QT_TR_NOOP("green"),
                                           QT_TR_NOOP("yellow"), QT_TR_NOOP("blue"), QT_TR_NOOP("magenta"),
                                           QT_TR_NOOP("cyan"), QT_TR_NOOP("white") };
    static const char* const codes[] = {
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        QT_TR_NOOP("flash"), QT_TR_NOOP("steady"), QT_TR_NOOP("end box"), QT_TR_NOOP("start box"),
        QT_TR_NOOP("normal height"), QT_TR_NOOP("double height"), QT_TR_NOOP("double width"), QT_TR_NOOP("double size"),
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        QT_TR_NOOP("conceal"), QT_TR_NOOP("joined blocks"), QT_TR_NOOP("separated blocks"), QT_TR_NOOP("escape"),
        QT_TR_NOOP("black background"), QT_TR_NOOP("new background"), QT_TR_NOOP("hold graphics"), QT_TR_NOOP("release graphics"),
    };
    QString what;
    if (c.control) {
        const int code = currentPage().text[size_t(m_row)][size_t(m_col)] & 0x1F;
        what = codes[code] ? tr(codes[code])
                           : code < 8 ? tr("%1 text").arg(tr(colours[code])) : tr("%1 graphics").arg(tr(colours[code & 7]));
        what = tr("code: %1").arg(what);
    } else {
        what = (c.mosaic ? tr("%1 graphics") : tr("%1 text")).arg(tr(colours[c.fg]));
    }
    return tr("Row %1, column %2 — %3").arg(m_row).arg(m_col + 1).arg(what);
}

void TeletextEditor::setCursor(int row, int column)
{
    row = std::clamp(row, 1, kLastRow);
    column = std::clamp(column, 0, kCols - 1);
    if (row == m_row && column == m_col)
        return;
    m_row = row;
    m_col = column;
    emit cursorChanged();
}

void TeletextEditor::moveCursor(int rows, int columns)
{
    int c = m_col + columns, r = m_row + rows;
    if (c < 0 && r > 1) {
        c = kCols - 1;
        r--;
    } else if (c >= kCols && r < kLastRow) {
        c = 0;
        r++;
    }
    setCursor(r, c);
}

void TeletextEditor::moveToEdge(bool end)
{
    int c = 0;
    if (end) { // after the last character of the row
        const auto& line = currentPage().text[size_t(m_row)];
        c = kCols;
        while (c > 0 && line[size_t(c - 1)] == 0x20)
            c--;
    }
    setCursor(m_row, c);
}

void TeletextEditor::newLine() { setCursor(m_row + 1, 0); }

void TeletextEditor::type(const QString& text)
{
    if (text.isEmpty())
        return;
    QString note;
    int row = m_row, col = m_col;
    edit([&](TeletextPage& p) {
        for (char32_t c : text.toStdU32String()) {
            if (c == U'\r')
                continue;
            if (c == U'\n') {
                col = 0;
                if (++row > kLastRow)
                    break;
                continue;
            }
            if (row > kLastRow)
                break;
            if (teletextFromUnicode(c, p.charset) < 0) {
                // another character set may have all the characters of the page
                const std::u32string all = pageText(p) + c;
                const int set = teletextCharsetFor(QString::fromUcs4(all.data(), qsizetype(all.size())).toStdString());
                if (std::all_of(all.begin(), all.end(), [set](char32_t k) { return teletextFromUnicode(k, set) >= 0; })) {
                    setCharset(p, set);
                    note = tr("Character set of the page: %1").arg(charsets().value(set));
                } else {
                    note = tr("“%1” does not exist in the character set of this page").arg(QString::fromUcs4(&c, 1));
                }
            }
            p.text[size_t(row)][size_t(col)] = teletextNearest(c, p.charset);
            if (++col >= kCols) {
                if (row >= kLastRow) {
                    col = kCols - 1;
                    break;
                }
                col = 0;
                row++;
            }
        }
    });
    setCursor(row, col);
    if (!note.isEmpty())
        say(note);
}

void TeletextEditor::setCharset(TeletextPage& p, int set)
{
    for (int r = 1; r <= kLastRow; r++) {
        auto& line = p.text[size_t(r)];
        const auto cells = decodeTeletextRow(line, r);
        for (size_t c = 0; c < line.size(); c++)
            if (!cells[c].control && !cells[c].mosaic)
                line[c] = teletextNearest(teletextToUnicode(line[c], p.charset), set);
    }
    p.charset = set;
}

void TeletextEditor::backspace()
{
    if (m_row == 1 && m_col == 0)
        return;
    moveCursor(0, -1);
    if (currentPage().text[size_t(m_row)][size_t(m_col)] != 0x20)
        edit([this](TeletextPage& p) { p.text[size_t(m_row)][size_t(m_col)] = 0x20; });
}

// The rest of the row moves left
void TeletextEditor::deleteCharacter()
{
    const auto& line = currentPage().text[size_t(m_row)];
    if (std::all_of(line.begin() + m_col, line.end(), [](uint8_t c) { return c == 0x20; }))
        return;
    edit([this](TeletextPage& p) {
        auto& l = p.text[size_t(m_row)];
        std::copy(l.begin() + m_col + 1, l.end(), l.begin() + m_col);
        l.back() = 0x20;
    });
}

void TeletextEditor::insertCode(int code) { insertCodes({ code }); }

void TeletextEditor::insertCodes(const QList<int>& codes)
{
    if (codes.isEmpty())
        return;
    int col = m_col;
    edit([&](TeletextPage& p) {
        for (int c : codes)
            if (col < kCols)
                p.text[size_t(m_row)][size_t(col++)] = uint8_t(c & 0x1F);
    });
    setCursor(m_row, col);
}

// Row 24 (Fastext prompts) stays in place
void TeletextEditor::insertRow()
{
    if (m_row >= kLastRow)
        return;
    edit([this](TeletextPage& p) {
        for (int r = kLastRow - 1; r > m_row; r--)
            p.text[size_t(r)] = p.text[size_t(r - 1)];
        p.text[size_t(m_row)].fill(0x20);
    });
}

void TeletextEditor::deleteRow()
{
    edit([this](TeletextPage& p) {
        for (int r = m_row; r < kLastRow - 1; r++)
            p.text[size_t(r)] = p.text[size_t(r + 1)];
        p.text[size_t(m_row < kLastRow ? kLastRow - 1 : kLastRow)].fill(0x20);
    });
}

void TeletextEditor::clearPage()
{
    edit([](TeletextPage& p) { p.clear(); });
    setCursor(1, 0);
}

void TeletextEditor::copyText()
{
    const TeletextPage& p = currentPage();
    QStringList lines;
    for (int r = 1; r <= kLastRow; r++) {
        QString s;
        for (const TeletextCell& c : decodeTeletextRow(p.text[size_t(r)], r)) {
            const char32_t u = c.control || c.mosaic ? U' ' : teletextToUnicode(c.code, p.charset);
            s += QString::fromUcs4(&u, 1);
        }
        while (s.endsWith(' '))
            s.chop(1);
        lines << s;
    }
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    QGuiApplication::clipboard()->setText(lines.join('\n'));
    say(tr("Text of the page copied"));
}

void TeletextEditor::pasteText() { type(QGuiApplication::clipboard()->text()); }

// ---------------------------------------------------------------------------
// block graphics

void TeletextEditor::setDrawing(bool on)
{
    if (on == m_drawing)
        return;
    m_drawing = on;
    emit drawingChanged();
}

void TeletextEditor::setDrawColour(int c)
{
    c = std::clamp(c, 1, 7);
    if (c == m_drawColour)
        return;
    m_drawColour = c;
    emit drawingChanged();
}

// Sets or clears one of the 2 x 3 blocks of a position. The colour of the
// graphics is a code that takes the position on the left: it is written
// there when needed, and the previous state comes back on the right if there
// is a free position.
void TeletextEditor::setPixel(TeletextPage& p, int x, int y)
{
    const int row = y / 3, col = x / 2;
    if (row < 1 || row > kLastRow || col < 0 || col >= kCols)
        return;
    static const uint8_t bits[3][2] = { { 0x01, 0x02 }, { 0x04, 0x08 }, { 0x10, 0x40 } };
    const uint8_t bit = bits[y % 3][x % 2];
    auto& line = p.text[size_t(row)];
    const auto before = decodeTeletextRow(line, row);

    if (m_erase) {
        if (before[size_t(col)].mosaic && !before[size_t(col)].control)
            line[size_t(col)] = uint8_t(line[size_t(col)] & ~bit);
        return;
    }
    if (col == 0)
        return; // no room for the colour code
    // mode in force at this position
    TeletextPage::Row probe = line;
    probe[size_t(col)] = 0x20;
    const TeletextCell at = decodeTeletextRow(probe, row)[size_t(col)];
    if (!at.mosaic || at.fg != m_drawColour) {
        line[size_t(col - 1)] = uint8_t(tt::MosaicBlack + m_drawColour);
        // give back their colour to the characters on the right
        const size_t right = size_t(col) + 1;
        if (right < line.size() && line[right] == 0x20) {
            size_t k = right;
            while (k < line.size() && line[k] == 0x20)
                k++;
            if (k < line.size() && line[k] >= 0x20) {
                const TeletextCell& r = before[k];
                const bool mosaic = isMosaicCode(line[k]) ? r.mosaic : at.mosaic;
                if (mosaic != true || r.fg != m_drawColour)
                    line[k - 1] = uint8_t((mosaic ? tt::MosaicBlack : tt::AlphaBlack) + r.fg);
            }
        }
    }
    const uint8_t old = line[size_t(col)];
    const bool wasMosaic = before[size_t(col)].mosaic && !before[size_t(col)].control;
    line[size_t(col)] = uint8_t((wasMosaic ? old : uint8_t(0x20)) | bit);
}

// One undo step for everything drawn until the button is released
void TeletextEditor::stroke(int x0, int y0, int x1, int y1)
{
    const int n = std::max({ std::abs(x1 - x0), std::abs(y1 - y0), 1 });
    std::vector<std::pair<int, int>> points;
    for (int i = 0; i <= n; i++) {
        const int x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
        if (y >= 3 && y < 75 && x >= (m_erase ? 0 : 2) && x < 80)
            points.emplace_back(x, y);
    }
    if (points.empty()) {
        if (x1 < 2 && !m_erase)
            say(tr("The first column is kept for the colour code of the graphics"));
        return;
    }
    edit([&](TeletextPage& p) {
        for (const auto& [x, y] : points)
            setPixel(p, x, y);
    });
    if (m_strokeStarted)
        m_undo.pop_back();
    m_strokeStarted = true;
    setCursor(y1 / 3, x1 / 2);
}

void TeletextEditor::beginStroke(int x, int y, bool erase)
{
    m_erase = erase;
    m_strokeStarted = false;
    m_strokeX = x;
    m_strokeY = y;
    stroke(x, y, x, y);
}

void TeletextEditor::strokeTo(int x, int y)
{
    if (x == m_strokeX && y == m_strokeY)
        return;
    stroke(m_strokeX, m_strokeY, x, y);
    m_strokeX = x;
    m_strokeY = y;
}

} // namespace sdr4atv
