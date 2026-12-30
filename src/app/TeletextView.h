// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "TeletextCanvas.h"
#include "TeletextEditor.h"

#include <QPointer>

namespace sdr4atv {

// The current page of the editor
class TeletextView : public TeletextCanvas
{
    Q_OBJECT
    Q_PROPERTY(sdr4atv::TeletextEditor* editor READ editor WRITE setEditor NOTIFY editorChanged)

public:
    explicit TeletextView(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;

    TeletextEditor* editor() const { return m_editor; }
    void setEditor(TeletextEditor* e);

signals:
    void editorChanged();

private:
    QPointer<TeletextEditor> m_editor;
};

} // namespace sdr4atv
