#include "CameraPreviewItem.h"

#include <QMutexLocker>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>

CameraPreviewItem::CameraPreviewItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

QRectF CameraPreviewItem::paintedRect() const
{
    return m_paintedRect;
}

bool CameraPreviewItem::hasFrame() const
{
    return m_hasFrame;
}

void CameraPreviewItem::setFrame(const QImage &frame)
{
    bool sizeChanged = false;
    bool frameStateChanged = false;
    {
        QMutexLocker locker(&m_mutex);
        m_frame = frame;
        if (frame.size() != m_frameSize) {
            m_frameSize = frame.size();
            sizeChanged = true;
        }
        const bool nowHas = !frame.isNull();
        if (nowHas != m_hasFrame) {
            m_hasFrame = nowHas;
            frameStateChanged = true;
        }
    }

    if (sizeChanged) {
        refreshPaintedRect();
    }
    if (frameStateChanged) {
        emit hasFrameChanged();
    }
    update();
}

void CameraPreviewItem::clear()
{
    setFrame(QImage());
}

void CameraPreviewItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        refreshPaintedRect();
        update();
    }
}

QRectF CameraPreviewItem::computeTargetRect(const QSize &frameSize) const
{
    const qreal itemW = width();
    const qreal itemH = height();
    if (itemW <= 0.0 || itemH <= 0.0 || frameSize.isEmpty()) {
        return {};
    }

    const QSizeF scaled = QSizeF(frameSize).scaled(QSizeF(itemW, itemH), Qt::KeepAspectRatio);
    const qreal x = (itemW - scaled.width()) * 0.5;
    const qreal y = (itemH - scaled.height()) * 0.5;
    return QRectF(x, y, scaled.width(), scaled.height());
}

void CameraPreviewItem::refreshPaintedRect()
{
    QSize frameSz;
    {
        QMutexLocker locker(&m_mutex);
        frameSz = m_frameSize;
    }
    const QRectF next = computeTargetRect(frameSz);
    if (next != m_paintedRect) {
        m_paintedRect = next;
        emit paintedRectChanged();
    }
}

QSGNode *CameraPreviewItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    QImage img;
    {
        QMutexLocker locker(&m_mutex);
        img = m_frame;
    }

    auto *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (img.isNull() || !window() || width() <= 0.0 || height() <= 0.0) {
        delete node;
        return nullptr;
    }

    if (!node) {
        node = new QSGSimpleTextureNode();
        node->setOwnsTexture(true);
    }

    QSGTexture *tex = window()->createTextureFromImage(img);
    node->setTexture(tex);
    node->setFiltering(QSGTexture::Linear);
    node->setRect(computeTargetRect(img.size()));
    return node;
}
