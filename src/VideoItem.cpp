#include "VideoItem.h"

#include "ControlMessages.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QWheelEvent>

namespace CM = ControlMessage;

VideoItem::VideoItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    setFlag(ItemIsFocusScope, false);
    setAcceptedMouseButtons(Qt::AllButtons);
    setActiveFocusOnTab(true);

    // Resizing the window is followed by requests for a display of the new size: one every
    // 100 ms while the user drags, and the last one comes 100 ms after the last change.
    m_resizeTimer.setSingleShot(true);
    m_resizeTimer.setInterval(100);
    connect(&m_resizeTimer, &QTimer::timeout, this, [this] {
        if (m_img.isNull())
            return;
        const QSize v = visibleSize();
        const QSize s(qRound(width()), qRound(height()));
        if (s.width() < 2 || s.height() < 2)
            return;
        if (qAbs(v.width() - s.width()) <= 1 && qAbs(v.height() - s.height()) <= 1) {
            m_lastRequested = QSize();
            return;
        }
        if (s == m_lastRequested) // asked already; the phone has not answered yet (or cannot)
            return;
        m_lastRequested = s;
        emit sizeRequested(s);
    });
}

void VideoItem::setCropBottom(int px)
{
    px = qMax(0, px);
    if (px == m_crop)
        return;
    m_crop = px;
    emit cropBottomChanged();
    m_dirty = true;
    update();
    if (!m_img.isNull())
        m_resizeTimer.start();
}

void VideoItem::setFrame(const QImage &image)
{
    if (image.isNull())
        return;
    const bool first = m_img.isNull();
    m_img = image;
    m_dirty = true;
    update();
    if (first) {
        m_lastRequested = QSize();
        emit hasFrameChanged();
        emit firstFrame();
        m_resizeTimer.start(); // the item may differ from the picture; make the display match
    }
}

void VideoItem::clear()
{
    if (m_img.isNull())
        return;
    m_img = QImage();
    m_touching = false;
    m_resizeTimer.stop();
    update();
    emit hasFrameChanged();
}

QSize VideoItem::visibleSize() const
{
    const int crop = m_crop < m_img.height() ? m_crop : 0;
    return QSize(m_img.width(), m_img.height() - crop);
}

// Where the picture is drawn: as big as fits, centered, same shape as the phone.
QRect VideoItem::targetRect() const
{
    const QSize v = visibleSize();
    if (v.isEmpty())
        return QRect();
    const QSize item(qRound(width()), qRound(height()));
    const QSize shown = v.scaled(item, Qt::KeepAspectRatio);
    return QRect(QPoint((item.width() - shown.width()) / 2, (item.height() - shown.height()) / 2), shown);
}

QSGNode *VideoItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (m_img.isNull() || !window()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true); // setTexture() below frees the previous picture
        node->setFiltering(QSGTexture::Linear);
        m_dirty = true;
    }
    if (m_dirty) {
        // A view on the top rows of the same buffer: the crop costs nothing. The texture
        // upload copies it, so the view only has to live until then.
        const QSize v = visibleSize();
        const QImage shown(m_img.constBits(), v.width(), v.height(), m_img.bytesPerLine(), m_img.format());
        node->setTexture(window()->createTextureFromImage(shown, QQuickWindow::TextureIsOpaque));
        m_dirty = false;
    }
    node->setRect(targetRect());
    return node;
}

void VideoItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size() && !m_img.isNull()) {
        if (!m_resizeTimer.isActive()) // not restarted: this is a throttle, not a debounce
            m_resizeTimer.start();
        update();
    }
}

// Item position -> position inside the video frame. Without clamp, outside the picture gives false.
bool VideoItem::toFrame(const QPoint &pos, QPoint &out, bool clamp) const
{
    if (m_img.isNull())
        return false;
    const QRect r = targetRect();
    if (r.isEmpty())
        return false;
    QPoint p = pos;
    if (!r.contains(p)) {
        if (!clamp)
            return false;
        p.setX(qBound(r.left(), p.x(), r.right()));
        p.setY(qBound(r.top(), p.y(), r.bottom()));
    }
    const QSize v = visibleSize();
    out.setX(qBound(0, int((p.x() - r.x()) * v.width() / double(r.width())), v.width() - 1));
    out.setY(qBound(0, int((p.y() - r.y()) * v.height() / double(r.height())), v.height() - 1));
    return true;
}

void VideoItem::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    QPoint pt;
    if (e->button() == Qt::LeftButton && toFrame(e->position().toPoint(), pt, false)) {
        m_touching = true;
        m_lastPoint = pt;
        emit message(CM::touch(CM::Down, pt, m_img.size()));
    } else if (e->button() == Qt::RightButton) {
        emit message(CM::backOrScreenOn(CM::Down));
        emit message(CM::backOrScreenOn(CM::Up));
    } else if (e->button() == Qt::MiddleButton) {
        emit message(CM::key(CM::Down, CM::KeyHome));
        emit message(CM::key(CM::Up, CM::KeyHome));
    }
    e->accept();
}

void VideoItem::mouseMoveEvent(QMouseEvent *e)
{
    QPoint pt;
    if (m_touching && toFrame(e->position().toPoint(), pt, true)) {
        m_lastPoint = pt;
        emit message(CM::touch(CM::Move, pt, m_img.size()));
    }
    e->accept();
}

void VideoItem::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_touching) {
        m_touching = false;
        QPoint pt;
        if (!toFrame(e->position().toPoint(), pt, true))
            pt = m_lastPoint;
        emit message(CM::touch(CM::Up, pt, m_img.size()));
    }
    e->accept();
}

// The mouse grab was taken away (a popup, the window lost focus): do not leave a finger down.
void VideoItem::mouseUngrabEvent()
{
    if (m_touching && !m_img.isNull()) {
        m_touching = false;
        emit message(CM::touch(CM::Up, m_lastPoint, m_img.size()));
    }
}

void VideoItem::wheelEvent(QWheelEvent *e)
{
    QPoint pt;
    if (toFrame(e->position().toPoint(), pt, false)) {
        emit message(CM::scroll(pt, m_img.size(), e->angleDelta().x() / 120.0, e->angleDelta().y() / 120.0));
        e->accept();
    } else {
        e->ignore();
    }
}

void VideoItem::keyPressEvent(QKeyEvent *e) { sendKey(e, true); }

void VideoItem::keyReleaseEvent(QKeyEvent *e)
{
    if (!e->isAutoRepeat())
        sendKey(e, false);
    else
        e->accept();
}

void VideoItem::sendKey(QKeyEvent *e, bool down)
{
    const CM::Action action = down ? CM::Down : CM::Up;
    quint32 code = 0;
    switch (e->key()) {
    case Qt::Key_Escape: code = CM::KeyBack; break;
    case Qt::Key_Backspace: code = CM::KeyDel; break;
    case Qt::Key_Return: case Qt::Key_Enter: code = CM::KeyEnter; break;
    case Qt::Key_Tab: code = CM::KeyTab; break;
    case Qt::Key_Up: code = CM::KeyDpadUp; break;
    case Qt::Key_Down: code = CM::KeyDpadDown; break;
    case Qt::Key_Left: code = CM::KeyDpadLeft; break;
    case Qt::Key_Right: code = CM::KeyDpadRight; break;
    case Qt::Key_Delete: code = CM::KeyForwardDel; break;
    case Qt::Key_Home: code = CM::KeyMoveHome; break;
    case Qt::Key_End: code = CM::KeyMoveEnd; break;
    case Qt::Key_PageUp: code = CM::KeyPageUp; break;
    case Qt::Key_PageDown: code = CM::KeyPageDown; break;
    default: break;
    }
    if (code) {
        emit message(CM::key(action, code));
        e->accept();
    } else if (down && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
               && !e->text().isEmpty() && e->text().at(0).isPrint()) {
        emit message(CM::text(e->text())); // printable characters go as text, so keyboard layouts just work
        e->accept();
    } else {
        e->ignore(); // not ours (shortcuts, modifier keys)
    }
}
