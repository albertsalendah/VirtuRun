#pragma once

#include <QByteArray>
#include <QImage>
#include <QPoint>
#include <QQuickItem>
#include <QSize>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Shows the phone's picture and turns mouse, wheel and keyboard input into scrcpy
// control messages. It knows nothing about the connection: feed it with setFrame()
// and send what it emits in message().
// Put a black Rectangle behind it; the picture keeps its shape and leaves bars when
// the item has a different shape.
class VideoItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    // Pixels at the bottom of every frame that are not shown (the virtual display's navigation bar).
    Q_PROPERTY(int cropBottom READ cropBottom WRITE setCropBottom NOTIFY cropBottomChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)

public:
    explicit VideoItem(QQuickItem *parent = nullptr);

    int cropBottom() const { return m_crop; }
    void setCropBottom(int px);
    bool hasFrame() const { return !m_img.isNull(); }

public slots:
    // Shows this picture (the newest one wins; older ones are not kept).
    void setFrame(const QImage &image);
    // Drops the picture, for example when the session ended.
    void clear();

signals:
    // A control message to send to the phone (see ControlMessages.h).
    void message(const QByteArray &message);
    // The item has a new size (at most every 100 ms while it is being resized, so the phone's
    // app follows the drag) or the first picture arrived, and the picture does not have the
    // item's size: ask the phone for a display of this size (the crop is not included).
    void sizeRequested(const QSize &size);
    void firstFrame();
    void cropBottomChanged();
    void hasFrameChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;

private:
    QSize visibleSize() const;
    QRect targetRect() const;
    bool toFrame(const QPoint &pos, QPoint &out, bool clamp) const;
    void sendKey(QKeyEvent *e, bool down);

    QImage m_img;
    bool m_dirty = false; // a new picture waits to be uploaded
    QTimer m_resizeTimer;
    QPoint m_lastPoint;   // last touch position in the frame
    QSize m_lastRequested; // the size asked for last; not asked for again until something changes
    int m_crop = 0;
    bool m_touching = false;
};
