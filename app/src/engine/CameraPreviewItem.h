#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickItem>
#include <QRectF>
#include <QtQmlIntegration/qqmlintegration.h>

class CameraPreviewItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QRectF paintedRect READ paintedRect NOTIFY paintedRectChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)

public:
    explicit CameraPreviewItem(QQuickItem *parent = nullptr);

    QRectF paintedRect() const;
    bool hasFrame() const;

    Q_INVOKABLE void setFrame(const QImage &frame);
    Q_INVOKABLE void clear();

signals:
    void paintedRectChanged();
    void hasFrameChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QRectF computeTargetRect(const QSize &frameSize) const;
    void refreshPaintedRect();

    mutable QMutex m_mutex;
    QImage m_frame;
    QSize m_frameSize;
    QRectF m_paintedRect;
    bool m_hasFrame = false;
};
