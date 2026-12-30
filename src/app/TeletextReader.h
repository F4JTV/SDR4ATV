// SPDX-License-Identifier: GPL-3.0-or-later
//
// The teletext of the programme being received, as a television offers it
// (QML: Rx.teletext), and the item that shows the page.
#pragma once

#include "../teletext/TeletextDecoder.h"
#include "TeletextCanvas.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

namespace sdr4atv {

struct TsProgram;

class TeletextReader : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY streamChanged) // the programme carries teletext
    Q_PROPERTY(int pageCount READ pageCount NOTIFY streamChanged)  // received so far
    Q_PROPERTY(QStringList subtitles READ subtitles NOTIFY streamChanged) // page numbers
    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)
    Q_PROPERTY(bool mix READ mix WRITE setMix NOTIFY pageChanged)
    Q_PROPERTY(bool reveal READ reveal WRITE setReveal NOTIFY pageChanged)
    Q_PROPERTY(bool hidden READ hasHidden NOTIFY pageChanged)    // the page has concealed text
    Q_PROPERTY(QString number READ numberText NOTIFY pageChanged) // "100", "1--" while it is typed
    Q_PROPERTY(bool waiting READ waiting NOTIFY pageChanged)     // not received yet
    Q_PROPERTY(int subpage READ subpageIndex NOTIFY pageChanged) // from 0
    Q_PROPERTY(int subpageCount READ subpageCount NOTIFY pageChanged)
    Q_PROPERTY(bool held READ held NOTIFY pageChanged)           // the subpage stays
    Q_PROPERTY(QStringList links READ links NOTIFY pageChanged)  // red, green, yellow, cyan; "" = none

public:
    explicit TeletextReader(TeletextDecoder& decoder, QObject* parent = nullptr);

    bool available() const { return m_available; }
    int pageCount() const { return m_pageCount; }
    QStringList subtitles() const { return m_subtitles; }
    bool isOpen() const { return m_open; }
    void setOpen(bool open);
    bool mix() const { return m_mix; }
    void setMix(bool mix);
    bool reveal() const { return m_reveal; }
    void setReveal(bool reveal);
    bool hasHidden() const { return m_hidden; }
    QString numberText() const;
    bool waiting() const { return !m_havePage; }
    int subpageIndex() const { return m_subpageIndex; }
    int subpageCount() const { return m_subpageCount; }
    bool held() const { return m_subpage >= 0; }
    QStringList links() const;

    Q_INVOKABLE void digit(int d);
    Q_INVOKABLE void openPage(const QString& number);
    Q_INVOKABLE void index();
    Q_INVOKABLE void step(int direction);        // next or previous page received
    Q_INVOKABLE void stepSubpage(int direction); // and stay there
    Q_INVOKABLE void follow();                   // the subpages as they come
    // A page number written in the page, at this position: "" = none
    Q_INVOKABLE QString numberAt(int row, int column) const;

    void update(const TsProgram* program); // every now and then while receiving

    // for the view
    const TeletextPage& page() const { return m_page; }
    TeletextPage::Row header() const;
    bool typing() const { return !m_typed.isEmpty(); }

signals:
    void streamChanged();
    void openChanged();
    void pageChanged();

private:
    void go(int number);
    void refresh(bool force = false);

    TeletextDecoder& m_decoder;
    QTimer m_timer, m_typing;
    bool m_available = false, m_open = false, m_mix = false, m_reveal = false, m_hidden = false;
    int m_pageCount = 0;
    int m_startPage = 0; // announced
    QStringList m_subtitles;
    QString m_typed;
    int m_number = 0;    // 0x100..0x899, 0 = not chosen yet
    int m_subpage = -1;  // -1: the last one received
    int m_subpageIndex = 0, m_subpageCount = 0;
    TeletextPage m_page;
    bool m_havePage = false;
    unsigned m_seen = 0;
};

class TeletextReaderView : public TeletextCanvas
{
    Q_OBJECT
    Q_PROPERTY(sdr4atv::TeletextReader* reader READ reader WRITE setReader NOTIFY readerChanged)

public:
    explicit TeletextReaderView(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    TeletextReader* reader() const { return m_reader; }
    void setReader(TeletextReader* r);

signals:
    void readerChanged();

private:
    QPointer<TeletextReader> m_reader;
};

} // namespace sdr4atv
