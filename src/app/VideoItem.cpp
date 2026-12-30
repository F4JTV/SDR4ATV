// SPDX-License-Identifier: GPL-3.0-or-later
#include "VideoItem.h"
#include "RxController.h"

#include <QQuickWindow>
#include <QSGImageNode>

namespace sdr4atv {

VideoItem::VideoItem(QQuickItem* parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(8);
    connect(&m_timer, &QTimer::timeout, this, &VideoItem::tick);
}

QObject* VideoItem::controller() const { return m_controller; }

void VideoItem::setController(QObject* c)
{
    auto* r = qobject_cast<RxController*>(c);
    if (r == m_controller)
        return;
    if (m_controller)
        disconnect(m_controller, nullptr, this, nullptr);
    m_controller = r;
    if (r)
        connect(r, &RxController::runningChanged, this, &VideoItem::updateState);
    updateState();
    emit controllerChanged();
}

void VideoItem::updateState()
{
    const bool run = m_controller && m_controller->running();
    if (run) {
        m_timer.start();
    } else {
        m_timer.stop();
        const bool had = hasPicture();
        m_image = {};
        m_changed = true;
        update();
        if (had)
            emit hasPictureChanged();
    }
}

void VideoItem::tick()
{
    PreviewPicture p;
    if (!m_controller || !m_controller->takePicture(p) || p.image.isNull())
        return;
    const bool had = hasPicture();
    m_image = std::move(p.image);
    m_changed = true;
    m_controller->setShownImage(m_image);
    update();
    if (!had)
        emit hasPictureChanged();
}

void VideoItem::geometryChange(const QRectF& now, const QRectF& before)
{
    QQuickItem::geometryChange(now, before);
    update();
}

QSGNode* VideoItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    auto* node = static_cast<QSGImageNode*>(old);
    if (m_image.isNull() || width() < 1 || height() < 1) {
        delete node;
        m_changed = true;
        return nullptr;
    }
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_changed = true;
    }
    if (m_changed) {
        node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureIsOpaque));
        m_changed = false;
    }
    const QSizeF s = QSizeF(m_image.size()).scaled(size(), Qt::KeepAspectRatio);
    node->setRect(QRectF((width() - s.width()) / 2, (height() - s.height()) / 2, s.width(), s.height()));
    node->setSourceRect(QRectF(QPointF(0, 0), QSizeF(m_image.size())));
    return node;
}

} // namespace sdr4atv
