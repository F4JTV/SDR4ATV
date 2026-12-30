// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

namespace sdr4atv {

class RxController;

// The received picture, shown when it is due (TsPlayer).
class VideoItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QObject* controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(bool hasPicture READ hasPicture NOTIFY hasPictureChanged)
public:
    explicit VideoItem(QQuickItem* parent = nullptr);

    QObject* controller() const;
    void setController(QObject* c);
    bool hasPicture() const { return !m_image.isNull(); }

signals:
    void controllerChanged();
    void hasPictureChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;

private:
    void updateState();
    void tick();

    QPointer<RxController> m_controller;
    QTimer m_timer;
    QImage m_image;
    bool m_changed = false;
};

} // namespace sdr4atv
