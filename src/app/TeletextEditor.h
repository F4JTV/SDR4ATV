// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../teletext/AutomaticPages.h"
#include "../teletext/TeletextCarousel.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <vector>

namespace sdr4atv {

class SettingsStore;

// The teletext pages and their editor (App.teletext in QML).
//
// Two kinds of pages: the automatic ones, written from the settings (service
// name, channel, modulation), and the user's. Changing an automatic page
// turns it into a page of the user. Every change goes to the feed at once,
// so it is on air a moment later, and is saved in teletext.tti.
class TeletextEditor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)
    Q_PROPERTY(QVariantList pages READ pages NOTIFY pagesChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY pagesChanged)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY pageChanged)
    Q_PROPERTY(QVariantMap page READ page NOTIFY pageChanged)
    Q_PROPERTY(int row READ row NOTIFY cursorChanged)
    Q_PROPERTY(int column READ column NOTIFY cursorChanged)
    Q_PROPERTY(QString cursorInfo READ cursorInfo NOTIFY cursorChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool drawing READ drawing WRITE setDrawing NOTIFY drawingChanged)
    Q_PROPERTY(int drawColour READ drawColour WRITE setDrawColour NOTIFY drawingChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(QStringList charsets READ charsets CONSTANT)

public:
    explicit TeletextEditor(SettingsStore* settings, QObject* parent = nullptr);
    ~TeletextEditor() override;

    std::shared_ptr<const TeletextFeed> feed() const { return m_feed; }
    // What the automatic pages say
    void setInfo(const TeletextInfo& info);
    // Header label from the settings (service name when empty)
    void updateLabel();

    bool isOpen() const { return m_open; }
    void setOpen(bool open);
    QVariantList pages() const { return m_list; }
    QString summary() const;
    int current() const { return m_current; }
    void setCurrent(int index);
    QVariantMap page() const;
    int row() const { return m_row; }
    int column() const { return m_col; }
    QString cursorInfo() const;
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    bool drawing() const { return m_drawing; }
    void setDrawing(bool on);
    int drawColour() const { return m_drawColour; }
    void setDrawColour(int c);
    QString message() const { return m_message; }
    static QStringList charsets();

    const TeletextPage& currentPage() const { return m_all[size_t(m_current)]; }
    std::string label() const { return m_label; }

    // ---- pages
    Q_INVOKABLE bool addPage(const QString& number);
    Q_INVOKABLE QString freePageNumber() const;
    Q_INVOKABLE void addSubpage();
    Q_INVOKABLE void removePage();
    Q_INVOKABLE void restoreAutomatic();
    // name: number, description, enabled, subtitle, newsflash, charset,
    // cycleTime, link0..link5
    Q_INVOKABLE void setValue(const QString& name, const QVariant& value);
    Q_INVOKABLE bool importFile(const QUrl& url);
    Q_INVOKABLE bool exportFile(const QUrl& url);

    // ---- text
    Q_INVOKABLE void setCursor(int row, int column);
    Q_INVOKABLE void moveCursor(int rows, int columns);
    Q_INVOKABLE void moveToEdge(bool end);
    Q_INVOKABLE void newLine();
    Q_INVOKABLE void type(const QString& text);
    Q_INVOKABLE void backspace();
    Q_INVOKABLE void deleteCharacter();
    Q_INVOKABLE void insertCode(int code);
    Q_INVOKABLE void insertCodes(const QList<int>& codes);
    Q_INVOKABLE void insertRow();
    Q_INVOKABLE void deleteRow();
    Q_INVOKABLE void clearPage();
    Q_INVOKABLE void copyText();
    Q_INVOKABLE void pasteText();

    // ---- block graphics: 80 x 75 pixels, row 0 included
    Q_INVOKABLE void beginStroke(int x, int y, bool erase);
    Q_INVOKABLE void strokeTo(int x, int y);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

signals:
    void openChanged();
    void pagesChanged();
    void pageChanged();    // selection, content or settings of the current page
    void cursorChanged();
    void historyChanged();
    void drawingChanged();
    void messageChanged();

private:
    struct State {
        std::vector<TeletextPage> custom;
        std::vector<int> hidden;
        int number = 0x100, subpage = 0;
        int row = 1, col = 0;
    };
    State state() const;
    void restore(const State& s);
    void remember();
    // Changes the current page (an automatic page becomes a page of the user)
    void edit(const std::function<void(TeletextPage&)>& change);
    void refreshCustom(const TeletextInfo& before);
    void rebuild(int number, int subpage);
    void hide(int number);
    QVariantList pageList() const;
    void publish();
    void say(const QString& message);
    void load();
    void save();
    void setPixel(TeletextPage& p, int x, int y);
    void stroke(int x0, int y0, int x1, int y1);
    void setCharset(TeletextPage& p, int set); // same text, other codes
    static QString numberText(int number);
    static int parseNumber(const QString& s); // 0 = not a page number
    static bool automaticNumber(int number);

    SettingsStore* m_settings;
    std::shared_ptr<TeletextFeed> m_feed = std::make_shared<TeletextFeed>();
    TeletextInfo m_info;
    std::string m_label = "SDR4ATV";
    std::vector<TeletextPage> m_custom; // pages of the user
    std::vector<int> m_hidden;          // automatic pages removed by the user
    std::vector<TeletextPage> m_all;    // both, sorted: never empty
    QVariantList m_list;                // the same for QML
    int m_current = 0;
    int m_row = 1, m_col = 0;
    bool m_open = false;
    bool m_drawing = false;
    int m_drawColour = 7;
    bool m_erase = false;
    bool m_strokeStarted = false; // the current stroke already is an undo step
    int m_strokeX = 0, m_strokeY = 0;
    QString m_message;
    std::vector<State> m_undo, m_redo;
    QTimer m_saveTimer;
    bool m_dirty = false;
};

} // namespace sdr4atv
