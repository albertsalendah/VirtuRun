#pragma once

#include <QByteArray>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QtGlobal>

// Builders for scrcpy 5.0.1 control messages (all integers big-endian).
// Wire format: server/.../control/ControlMessageReader.java in the scrcpy source.
namespace ControlMessage {

enum Type {
    Keycode = 0,
    Text = 1,
    Touch = 2,
    Scroll = 3,
    BackOrScreenOn = 4,
    StartApp = 16,
    ResetVideo = 17,
    ResizeDisplay = 21
};
enum Action { Down = 0, Up = 1, Move = 2 };
enum AndroidKey {
    KeyHome = 3, KeyBack = 4, KeyDpadUp = 19, KeyDpadDown = 20, KeyDpadLeft = 21, KeyDpadRight = 22,
    KeyTab = 61, KeyEnter = 66, KeyDel = 67, KeyPageUp = 92, KeyPageDown = 93, KeyForwardDel = 112,
    KeyMoveHome = 122, KeyMoveEnd = 123
};

// Reads a big-endian u32 (used for the video stream headers too).
inline quint32 be32(const uchar *p)
{
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3];
}

namespace detail {
inline void u8(QByteArray &b, quint8 v) { b.append(char(v)); }
inline void u16(QByteArray &b, quint16 v) { u8(b, v >> 8); u8(b, v & 0xFF); }
inline void u32(QByteArray &b, quint32 v) { u16(b, v >> 16); u16(b, v & 0xFFFF); }
inline void u64(QByteArray &b, quint64 v) { u32(b, quint32(v >> 32)); u32(b, quint32(v & 0xFFFFFFFFu)); }
// The size the position refers to is sent along; the server rescales it.
inline void position(QByteArray &b, const QPoint &p, const QSize &frame)
{
    u32(b, quint32(p.x()));
    u32(b, quint32(p.y()));
    u16(b, quint16(frame.width()));
    u16(b, quint16(frame.height()));
}
} // namespace detail

// "+" prefix = force-stop first, "?" prefix = search by app name.
inline QByteArray startApp(const QString &name)
{
    const QByteArray n = name.toUtf8().left(255);
    QByteArray b;
    detail::u8(b, StartApp);
    detail::u8(b, quint8(n.size()));
    b.append(n);
    return b;
}

inline QByteArray resetVideo()
{
    QByteArray b;
    detail::u8(b, ResetVideo);
    return b;
}

inline QByteArray resizeDisplay(const QSize &s)
{
    QByteArray b;
    detail::u8(b, ResizeDisplay);
    detail::u16(b, quint16(s.width()));
    detail::u16(b, quint16(s.height()));
    return b;
}

// Same values scrcpy sends for a mouse: pointer id -1, primary button, full pressure while down.
inline QByteArray touch(Action action, const QPoint &p, const QSize &frame)
{
    const bool pressed = action != Up;
    QByteArray b;
    detail::u8(b, Touch);
    detail::u8(b, action);
    detail::u64(b, quint64(-1));
    detail::position(b, p, frame);
    detail::u16(b, pressed ? 0xFFFF : 0);
    detail::u32(b, action == Move ? 0 : 1); // action button
    detail::u32(b, pressed ? 1 : 0);        // buttons held
    return b;
}

// h and v are wheel steps (120 units = 1); the server expects value/16 in 15-bit fixed point.
inline QByteArray scroll(const QPoint &p, const QSize &frame, double h, double v)
{
    auto fixed = [](double x) { return quint16(qint16(qBound(-1.0, x / 16.0, 1.0) * 32767)); };
    QByteArray b;
    detail::u8(b, Scroll);
    detail::position(b, p, frame);
    detail::u16(b, fixed(h));
    detail::u16(b, fixed(v));
    detail::u32(b, 0);
    return b;
}

inline QByteArray key(Action action, quint32 code)
{
    QByteArray b;
    detail::u8(b, Keycode);
    detail::u8(b, action);
    detail::u32(b, code);
    detail::u32(b, 0); // repeat
    detail::u32(b, 0); // meta state
    return b;
}

inline QByteArray text(const QString &t)
{
    const QByteArray u = t.toUtf8();
    QByteArray b;
    detail::u8(b, Text);
    detail::u32(b, quint32(u.size()));
    b.append(u);
    return b;
}

inline QByteArray backOrScreenOn(Action action)
{
    QByteArray b;
    detail::u8(b, BackOrScreenOn);
    detail::u8(b, action);
    return b;
}

// True for the release half of a Back press (key event or back-or-screen-on).
inline bool isBackRelease(const QByteArray &m)
{
    if (m.size() == 2 && quint8(m[0]) == BackOrScreenOn)
        return quint8(m[1]) == Up;
    return m.size() == 14 && quint8(m[0]) == Keycode && quint8(m[1]) == Up && quint8(m[5]) == KeyBack;
}

} // namespace ControlMessage
