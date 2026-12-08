// Spike 3: decode scrcpy's H.264 stream with FFmpeg and show it in a window.
// Resizing the window resizes the virtual display (flex display).
// Mouse = touch (left), Back (right click), Home (middle click); wheel scrolls;
// keyboard types text; Back/Home buttons under the video.
//   scrcpy-viewer <serial> [--start-app=+com.pkg] [--new-display=WxH/DPI]
//                 [--navbar] [--no-decorations] [--nav-crop=PX] [--debug] [--server=/path] [--adb=adb] [--save-frames=dir]
#include <QApplication>
#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>
#include <atomic>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

static bool g_debug = false;
#define DBG(...) do { if (g_debug) qInfo(__VA_ARGS__); } while (0)

static const char *kVersion = "5.0.1";
static const char *kRemoteJar = "/data/local/tmp/scrcpy-server-spike.jar";

struct Config {
    QString adb = "adb";
    QString serial;
    QString serverFile = "/usr/share/scrcpy/scrcpy-server";
    QString newDisplay;          // WxH/DPI; empty = chosen to fit the screen
    QString startApp;
    QString saveDir;
    bool decorations = true;     // system decorations on: Home works and the app gets real insets
    bool showNavbar = false;     // decorations draw a navigation bar at the bottom; hidden by cropping it out
    int navCrop = -1;            // px to crop at the bottom; -1 = 48dp at the display density
};

static int displayDpi(const QString &newDisplay)
{
    const int slash = newDisplay.indexOf('/');
    return slash >= 0 ? newDisplay.mid(slash + 1).toInt() : 160;
}
static int navCropPx(const Config &c, int dpi)
{
    if (!c.decorations || c.showNavbar) return 0;
    return c.navCrop >= 0 ? c.navCrop : int(48 * dpi / 160.0 + 0.5);
}

static quint32 be32(const uchar *p) { return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3]; }

// ---------------------------------------------------------------- decoder
class H264Decoder
{
public:
    H264Decoder()
    {
        const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        m_ctx = avcodec_alloc_context3(codec);
        m_ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
        m_ctx->thread_count = 1; // frame threads would add latency
        m_ok = avcodec_open2(m_ctx, codec, nullptr) == 0;
        m_pkt = av_packet_alloc();
        m_frame = av_frame_alloc();
    }
    ~H264Decoder()
    {
        sws_freeContext(m_sws);
        av_frame_free(&m_frame);
        av_packet_free(&m_pkt);
        avcodec_free_context(&m_ctx);
    }
    // Feeds one packet. Returns true if a picture came out (the newest is in img).
    bool decode(const QByteArray &data, QImage &img)
    {
        if (!m_ok || av_new_packet(m_pkt, data.size()) < 0) return false;
        memcpy(m_pkt->data, data.constData(), size_t(data.size()));
        const int r = avcodec_send_packet(m_ctx, m_pkt);
        av_packet_unref(m_pkt);
        if (r < 0) {
            char err[128];
            av_strerror(r, err, sizeof err);
            DBG("decoder: send_packet failed (%d): %s", r, err);
            return false;
        }
        bool got = false;
        while (avcodec_receive_frame(m_ctx, m_frame) == 0) {
            const int w = m_frame->width, h = m_frame->height;
            m_sws = sws_getCachedContext(m_sws, w, h, AVPixelFormat(m_frame->format), w, h,
                                         AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);
            // swscale's SIMD code can write a few bytes past the last row, so the buffer
            // is padded (a plain QImage buffer corrupts the heap).
            const int stride = w * 4;
            uchar *buf = new uchar[size_t(stride) * size_t(h) + 64];
            uint8_t *dst[1] = {buf};
            int dstStride[1] = {stride};
            sws_scale(m_sws, m_frame->data, m_frame->linesize, 0, h, dst, dstStride);
            // swscale does not reliably write the alpha byte; undefined alpha makes frames see-through.
            quint32 *px = reinterpret_cast<quint32 *>(buf);
            for (size_t i = 0, n = size_t(w) * size_t(h); i < n; ++i) px[i] |= 0xFF000000u;
            img = QImage(buf, w, h, stride, QImage::Format_RGB32, [](void *p) { delete[] static_cast<uchar *>(p); }, buf);
            got = true;
        }
        return got;
    }

private:
    AVCodecContext *m_ctx = nullptr;
    AVPacket *m_pkt = nullptr;
    AVFrame *m_frame = nullptr;
    SwsContext *m_sws = nullptr;
    bool m_ok = false;
};

// ---------------------------------------------------------------- network thread
class Receiver : public QThread
{
    Q_OBJECT
public:
    explicit Receiver(const Config &c) : m_cfg(c) {}
    void stop() { m_stop = true; }
    void setNewDisplay(const QString &s) { m_cfg.newDisplay = s; }

signals:
    void frame(const QImage &img);
    void controlReady(QTcpSocket *control);
    void status(const QString &text);

protected:
    void run() override
    {
        // 1. push the server file
        emit status("pushing server...");
        if (!adb({"push", m_cfg.serverFile, kRemoteJar})) return fail("adb push failed");

        // 2. local listener + reverse tunnel
        QTcpServer listener;
        if (!listener.listen(QHostAddress::LocalHost, 0)) return fail("listen failed");
        const quint32 scid = QRandomGenerator::global()->generate() & 0x7FFFFFFF;
        const QString scidHex = QString("%1").arg(scid, 8, 16, QChar('0'));
        const QString sockName = "scrcpy_" + scidHex;
        if (!adb({"reverse", "localabstract:" + sockName, "tcp:" + QString::number(listener.serverPort())}))
            return fail("adb reverse failed");

        // 3. start the server
        QStringList sargs{"-s", m_cfg.serial, "shell", QString("CLASSPATH=") + kRemoteJar, "app_process", "/",
                          "com.genymobile.scrcpy.Server", kVersion, "scid=" + scidHex, "log_level=info",
                          "audio=false", "clipboard_autosync=false", "new_display=" + m_cfg.newDisplay,
                          "flex_display=true"};
        if (!m_cfg.decorations) sargs << "vd_system_decorations=false";
        QProcess server;
        server.setProcessChannelMode(QProcess::ForwardedChannels);
        server.start(m_cfg.adb, sargs);
        emit status("starting server...");

        QTcpSocket *video = accept(listener, 15000);
        QTcpSocket *control = video ? accept(listener, 5000) : nullptr;
        if (video && control) {
            run2(video, control);
        } else {
            fail("server did not connect");
        }

        server.kill();
        server.waitForFinished(2000);
        adb({"reverse", "--remove", "localabstract:" + sockName});
    }

private:
    void run2(QTcpSocket *video, QTcpSocket *control)
    {
        // Hand the control socket to the GUI thread, which sends touch/resize/etc.
        control->setParent(nullptr);
        control->moveToThread(qApp->thread());
        emit controlReady(control);

        char name[64];
        uchar hdr[12];
        if (!readFully(video, name, 64) || !readFully(video, reinterpret_cast<char *>(hdr), 4))
            return fail("no device meta");
        name[63] = 0;
        emit status(QString("connected: %1").arg(name));

        H264Decoder decoder;
        QByteArray config; // SPS/PPS, glued in front of the next packet
        while (!m_stop) {
            if (!readFully(video, reinterpret_cast<char *>(hdr), 12)) break;
            if (hdr[0] & 0x80) { // session packet: video size (the decoded frames carry it too)
                DBG("stream: SESSION %ux%u%s", be32(hdr + 4), be32(hdr + 8), (hdr[3] & 1) ? " (client resized)" : "");
                continue;
            }
            const bool isConfig = hdr[0] & 0x40;
            QByteArray payload(int(be32(hdr + 8)), 0);
            if (!readFully(video, payload.data(), payload.size())) break;
            if (isConfig) { DBG("stream: config packet, %d bytes", int(payload.size())); config = payload; continue; }
            if (!config.isEmpty()) { payload.prepend(config); config.clear(); }
            QImage img;
            if (decoder.decode(payload, img)) emit frame(img);
            else DBG("decoder: no picture from packet of %d bytes", int(payload.size()));
        }
        if (!m_stop) { DBG("stream: ended"); emit status("stream ended"); }
    }

    QTcpSocket *accept(QTcpServer &l, int timeoutMs)
    {
        for (int waited = 0; waited < timeoutMs && !m_stop; waited += 200)
            if (l.hasPendingConnections() || l.waitForNewConnection(200))
                return l.nextPendingConnection();
        return nullptr;
    }

    bool readFully(QTcpSocket *s, char *buf, qint64 len)
    {
        qint64 got = 0;
        int idle = 0;
        while (got < len && !m_stop) {
            if (s->bytesAvailable() == 0 && !s->waitForReadyRead(200)) {
                if (s->state() != QAbstractSocket::ConnectedState || (idle += 200) > 60000) return false;
                continue;
            }
            idle = 0;
            const qint64 r = s->read(buf + got, len - got);
            if (r < 0) return false;
            got += r;
        }
        return got == len;
    }

    bool adb(const QStringList &args)
    {
        QProcess p;
        p.setProcessChannelMode(QProcess::ForwardedChannels);
        p.start(m_cfg.adb, QStringList{"-s", m_cfg.serial} + args);
        if (!p.waitForFinished(15000)) { p.kill(); return false; }
        return p.exitCode() == 0;
    }

    void fail(const QString &msg) { emit status(msg); }

    Config m_cfg;
    std::atomic<bool> m_stop{false};
};

// ---------------------------------------------------------------- control messages
// Wire format: see server/.../control/ControlMessageReader.java (all integers big-endian).
namespace msg {
enum Type { Keycode = 0, Text = 1, Touch = 2, Scroll = 3, BackOrScreenOn = 4, StartApp = 16, ResetVideo = 17, ResizeDisplay = 21 };
enum Action { Down = 0, Up = 1, Move = 2 };
enum AndroidKey {
    KeyHome = 3, KeyBack = 4, KeyDpadUp = 19, KeyDpadDown = 20, KeyDpadLeft = 21, KeyDpadRight = 22,
    KeyTab = 61, KeyEnter = 66, KeyDel = 67, KeyPageUp = 92, KeyPageDown = 93, KeyForwardDel = 112,
    KeyMoveHome = 122, KeyMoveEnd = 123
};

static void u8(QByteArray &b, quint8 v) { b.append(char(v)); }
static void u16(QByteArray &b, quint16 v) { u8(b, v >> 8); u8(b, v & 0xFF); }
static void u32(QByteArray &b, quint32 v) { u16(b, v >> 16); u16(b, v & 0xFFFF); }
static void u64(QByteArray &b, quint64 v) { u32(b, quint32(v >> 32)); u32(b, quint32(v & 0xFFFFFFFFu)); }

static QByteArray startApp(const QString &name)
{
    const QByteArray n = name.toUtf8().left(255); // "+" prefix = force-stop first
    QByteArray b;
    u8(b, StartApp);
    u8(b, quint8(n.size()));
    b.append(n);
    return b;
}
static QByteArray resetVideo()
{
    QByteArray b;
    u8(b, ResetVideo);
    return b;
}
// True for the release half of a Back press (key event or back-or-screen-on).
static bool isBackRelease(const QByteArray &m)
{
    if (m.size() == 2 && quint8(m[0]) == BackOrScreenOn) return quint8(m[1]) == Up;
    return m.size() == 14 && quint8(m[0]) == Keycode && quint8(m[1]) == Up && quint8(m[5]) == KeyBack;
}
static QByteArray resizeDisplay(const QSize &s)
{
    QByteArray b;
    u8(b, ResizeDisplay);
    u16(b, quint16(s.width()));
    u16(b, quint16(s.height()));
    return b;
}
static void position(QByteArray &b, const QPoint &p, const QSize &frame)
{
    u32(b, quint32(p.x()));
    u32(b, quint32(p.y()));
    u16(b, quint16(frame.width())); // the size the position refers to; the server rescales it
    u16(b, quint16(frame.height()));
}
// Same values scrcpy sends for a mouse: pointer id -1, primary button, full pressure while down.
static QByteArray touch(Action action, const QPoint &p, const QSize &frame)
{
    const bool pressed = action != Up;
    QByteArray b;
    u8(b, Touch);
    u8(b, action);
    u64(b, quint64(-1));
    position(b, p, frame);
    u16(b, pressed ? 0xFFFF : 0);
    u32(b, action == Move ? 0 : 1); // action button
    u32(b, pressed ? 1 : 0);        // buttons held
    return b;
}
static QByteArray scroll(const QPoint &p, const QSize &frame, double h, double v)
{
    auto fixed = [](double x) { return quint16(qint16(qBound(-1.0, x / 16.0, 1.0) * 32767)); };
    QByteArray b;
    u8(b, Scroll);
    position(b, p, frame);
    u16(b, fixed(h));
    u16(b, fixed(v));
    u32(b, 0);
    return b;
}
static QByteArray key(Action action, quint32 code)
{
    QByteArray b;
    u8(b, Keycode);
    u8(b, action);
    u32(b, code);
    u32(b, 0); // repeat
    u32(b, 0); // meta state
    return b;
}
static QByteArray text(const QString &t)
{
    const QByteArray u = t.toUtf8();
    QByteArray b;
    u8(b, Text);
    u32(b, quint32(u.size()));
    b.append(u);
    return b;
}
static QByteArray backOrScreenOn(Action action)
{
    QByteArray b;
    u8(b, BackOrScreenOn);
    u8(b, action);
    return b;
}
} // namespace msg

// ---------------------------------------------------------------- video widget
class VideoView : public QWidget
{
    Q_OBJECT
public:
    VideoView()
    {
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(160, 160);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        m_resizeTimer.setSingleShot(true);
        m_resizeTimer.setInterval(150);
        connect(&m_resizeTimer, &QTimer::timeout, this, [this] {
            if (m_img.isNull()) return;
            const QSize v = visibleSize();
            if (qAbs(v.width() - width()) > 1 || qAbs(v.height() - height()) > 1) emit wantSize(size());
        });
    }
    // Returns true for the first picture.
    bool setFrame(const QImage &img)
    {
        const bool first = m_img.isNull();
        m_img = img;
        if (first) m_resizeTimer.start(); // the window may differ from the picture; make the display match
        update();
        return first;
    }
    void setCrop(int bottomPx) { m_crop = bottomPx; }
    void setHint(const QSize &s) { m_hint = s; }
    QSize sizeHint() const override { return m_img.isNull() ? m_hint : visibleSize(); }

signals:
    void message(const QByteArray &m);
    void wantSize(const QSize &s); // the user stopped resizing: ask the phone for this size

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        if (m_img.isNull()) return;
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(targetRect(), m_img, QRect(QPoint(0, 0), visibleSize()));
    }
    void resizeEvent(QResizeEvent *) override
    {
        if (!m_img.isNull()) m_resizeTimer.start();
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        setFocus();
        QPoint pt;
        if (e->button() == Qt::LeftButton && toFrame(e->pos(), pt, false)) {
            m_touching = true;
            emit message(msg::touch(msg::Down, pt, m_img.size()));
        } else if (e->button() == Qt::RightButton) {
            emit message(msg::backOrScreenOn(msg::Down));
            emit message(msg::backOrScreenOn(msg::Up));
        } else if (e->button() == Qt::MiddleButton) {
            emit message(msg::key(msg::Down, msg::KeyHome));
            emit message(msg::key(msg::Up, msg::KeyHome));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        QPoint pt;
        if (m_touching && toFrame(e->pos(), pt, true)) emit message(msg::touch(msg::Move, pt, m_img.size()));
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        QPoint pt;
        if (e->button() == Qt::LeftButton && m_touching) {
            m_touching = false;
            if (toFrame(e->pos(), pt, true)) emit message(msg::touch(msg::Up, pt, m_img.size()));
        }
    }
    void wheelEvent(QWheelEvent *e) override
    {
        QPoint pt;
        if (toFrame(e->position().toPoint(), pt, false))
            emit message(msg::scroll(pt, m_img.size(), e->angleDelta().x() / 120.0, e->angleDelta().y() / 120.0));
    }
    void keyPressEvent(QKeyEvent *e) override { sendKey(e, msg::Down); }
    void keyReleaseEvent(QKeyEvent *e) override
    {
        if (!e->isAutoRepeat()) sendKey(e, msg::Up);
    }

private:
    QRect targetRect() const
    {
        QRect r(QPoint(0, 0), visibleSize().scaled(size(), Qt::KeepAspectRatio));
        r.moveCenter(rect().center());
        return r;
    }
    // Widget position -> position inside the video frame. Without clamp, outside the picture gives false.
    bool toFrame(const QPoint &pos, QPoint &out, bool clamp) const
    {
        if (m_img.isNull()) return false;
        const QRect r = targetRect();
        if (r.isEmpty()) return false;
        QPoint p = pos;
        if (!r.contains(p)) {
            if (!clamp) return false;
            p.setX(qBound(r.left(), p.x(), r.right()));
            p.setY(qBound(r.top(), p.y(), r.bottom()));
        }
        const QSize v = visibleSize();
        out.setX(qBound(0, int((p.x() - r.x()) * v.width() / double(r.width())), v.width() - 1));
        out.setY(qBound(0, int((p.y() - r.y()) * v.height() / double(r.height())), v.height() - 1));
        return true;
    }
    void sendKey(QKeyEvent *e, msg::Action action)
    {
        quint32 code = 0;
        switch (e->key()) {
        case Qt::Key_Escape: code = msg::KeyBack; break;
        case Qt::Key_Backspace: code = msg::KeyDel; break;
        case Qt::Key_Return: case Qt::Key_Enter: code = msg::KeyEnter; break;
        case Qt::Key_Tab: code = msg::KeyTab; break;
        case Qt::Key_Up: code = msg::KeyDpadUp; break;
        case Qt::Key_Down: code = msg::KeyDpadDown; break;
        case Qt::Key_Left: code = msg::KeyDpadLeft; break;
        case Qt::Key_Right: code = msg::KeyDpadRight; break;
        case Qt::Key_Delete: code = msg::KeyForwardDel; break;
        case Qt::Key_Home: code = msg::KeyMoveHome; break;
        case Qt::Key_End: code = msg::KeyMoveEnd; break;
        case Qt::Key_PageUp: code = msg::KeyPageUp; break;
        case Qt::Key_PageDown: code = msg::KeyPageDown; break;
        default: break;
        }
        if (code) {
            emit message(msg::key(action, code));
        } else if (action == msg::Down && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
                   && !e->text().isEmpty() && e->text().at(0).isPrint()) {
            emit message(msg::text(e->text())); // printable characters go as text, so layouts just work
        }
    }

    // The part of the picture that is shown (the cropped navigation bar is left out).
    QSize visibleSize() const
    {
        const int crop = m_crop < m_img.height() ? m_crop : 0;
        return QSize(m_img.width(), m_img.height() - crop);
    }

    QImage m_img;
    QTimer m_resizeTimer;
    QSize m_hint{600, 900};
    int m_crop = 0;
    bool m_touching = false;
};

// ---------------------------------------------------------------- main window
class Viewer : public QWidget
{
    Q_OBJECT
public:
    Viewer(const Config &c, const QSize &viewHint) : m_cfg(c), m_rx(c)
    {
        setWindowTitle("scrcpy-viewer");
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(0);
        m_view = new VideoView;
        m_view->setHint(viewHint);
        m_explicitDisplay = !c.newDisplay.isEmpty();
        lay->addWidget(m_view, 1);

        auto *bar = new QHBoxLayout;
        bar->setContentsMargins(4, 4, 4, 4);
        for (const auto &b : {std::pair<QString, int>{"Back", msg::KeyBack}, {"Home", msg::KeyHome}}) {
            auto *btn = new QPushButton(b.first);
            btn->setFocusPolicy(Qt::NoFocus); // keep keyboard focus on the video
            const quint32 code = quint32(b.second);
            connect(btn, &QPushButton::clicked, this, [this, code] {
                send(msg::key(msg::Down, code));
                send(msg::key(msg::Up, code));
            });
            bar->addWidget(btn);
        }
        auto *openApp = new QPushButton("Open app");
        openApp->setFocusPolicy(Qt::NoFocus);
        openApp->setEnabled(!m_cfg.startApp.isEmpty());
        connect(openApp, &QPushButton::clicked, this, [this] {
            // Same package without the "+" force-stop prefix: starts it, or brings it to the front
            QString name = m_cfg.startApp;
            if (name.startsWith('+')) name.remove(0, 1);
            send(msg::startApp(name));
        });
        bar->addWidget(openApp);
        lay->addLayout(bar);
        resize(lay->sizeHint()); // explicit size: otherwise Qt limits a new window to 2/3 of the screen

        // The encoder only sends a frame when the picture changes, so when Back closes the app
        // (empty display) the window would keep showing the old picture. Ask for a fresh frame.
        m_resetTimer.setSingleShot(true);
        m_resetTimer.setInterval(400);
        connect(&m_resetTimer, &QTimer::timeout, this, [this] { send(msg::resetVideo()); });

        connect(m_view, &VideoView::message, this, &Viewer::send);
        connect(m_view, &VideoView::wantSize, this, [this](const QSize &s) {
            QSettings().setValue("viewer/size", s); // next start opens at this size
            send(msg::resizeDisplay(QSize(s.width(), s.height() + m_crop)));
        });
        connect(&m_rx, &Receiver::frame, this, &Viewer::onFrame);
        connect(&m_rx, &Receiver::controlReady, this, &Viewer::onControl);
        connect(&m_rx, &Receiver::status, this, [this](const QString &s) { setWindowTitle("scrcpy-viewer - " + s); });
    }
    // Called once the window is shown: the display gets the size the window really has.
    void begin()
    {
        if (m_cfg.newDisplay.isEmpty()) {
            QSize v = m_view->size();
            if (v.width() < 160 || v.height() < 160) v = m_view->sizeHint();
            m_cfg.newDisplay = QString("%1x%2/210").arg(v.width() & ~1).arg((v.height() + navCropPx(m_cfg, 210)) & ~1);
        }
        m_crop = navCropPx(m_cfg, displayDpi(m_cfg.newDisplay));
        m_view->setCrop(m_crop);
        DBG("display: %s, navigation bar crop %d px", qPrintable(m_cfg.newDisplay), m_crop);
        m_rx.setNewDisplay(m_cfg.newDisplay);
        m_rx.start();
    }
    ~Viewer() override
    {
        m_rx.stop();
        m_rx.wait(8000);
        delete m_control;
    }
    VideoView *view() const { return m_view; }

private slots:
    void onFrame(const QImage &img)
    {
        if (img.size() != m_lastFrame) { DBG("frame: size now %dx%d", img.width(), img.height()); m_lastFrame = img.size(); }
        if (m_view->setFrame(img) && m_explicitDisplay) adjustSize(); // explicit size: window follows the picture
        if (!m_cfg.saveDir.isEmpty() && m_saved < 3) {
            QDir().mkpath(m_cfg.saveDir);
            img.save(QString("%1/frame%2_%3x%4.png").arg(m_cfg.saveDir).arg(m_saved++).arg(img.width()).arg(img.height()));
        }
    }
    void onControl(QTcpSocket *control)
    {
        m_control = control;
        connect(control, &QTcpSocket::disconnected, control, [] { DBG("control: socket DISCONNECTED"); });
        connect(control, &QTcpSocket::errorOccurred, control, [control] { DBG("control: socket error: %s", qPrintable(control->errorString())); });
        connect(control, &QTcpSocket::readyRead, control, [control] { control->readAll(); }); // drop device messages
        if (!m_cfg.startApp.isEmpty()) send(msg::startApp(m_cfg.startApp));
    }

private:
    void send(const QByteArray &m)
    {
        if (msg::isBackRelease(m)) m_resetTimer.start();
        if (g_debug && !m.isEmpty() && m[0] != 2) // touch events are too chatty to log
            DBG("control: send type=%d (%d bytes)%s", int(m[0]), int(m.size()), m_control ? "" : " - NO CONTROL SOCKET");
        if (m_control) m_control->write(m);
    }

    Config m_cfg;
    Receiver m_rx;
    VideoView *m_view = nullptr;
    QTcpSocket *m_control = nullptr;
    QSize m_lastFrame;
    QTimer m_resetTimer;
    int m_crop = 0;
    bool m_explicitDisplay = false;
    int m_saved = 0;
};

// The phone's real screen shape (width / height, portrait), from "adb shell wm size". 0 if unknown.
static double phoneAspect(const Config &c)
{
    QProcess p;
    p.start(c.adb, {"-s", c.serial, "shell", "wm", "size"});
    if (!p.waitForFinished(4000)) { p.kill(); return 0; }
    const QStringList lines = QString::fromUtf8(p.readAllStandardOutput()).split('\n');
    QString use;
    for (const QString &l : lines) { // "Override size" (if set) is what the phone really uses
        if (l.startsWith("Override size")) use = l;
        else if (l.startsWith("Physical size") && use.isEmpty()) use = l;
    }
    const QRegularExpressionMatch m = QRegularExpression("(\\d+)x(\\d+)").match(use);
    if (!m.hasMatch()) return 0;
    const double a = m.captured(1).toDouble(), b = m.captured(2).toDouble();
    return a > 0 && b > 0 ? qMin(a, b) / qMax(a, b) : 0;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Config cfg;
    for (const QString &a : app.arguments().mid(1)) {
        if (a.startsWith("--server=")) cfg.serverFile = a.mid(9);
        else if (a.startsWith("--adb=")) cfg.adb = a.mid(6);
        else if (a.startsWith("--new-display=")) cfg.newDisplay = a.mid(14);
        else if (a.startsWith("--start-app=")) cfg.startApp = a.mid(12);
        else if (a.startsWith("--save-frames=")) cfg.saveDir = a.mid(14);
        else if (a == "--no-decorations") cfg.decorations = false;
        else if (a == "--navbar") cfg.showNavbar = true;
        else if (a.startsWith("--nav-crop=")) cfg.navCrop = a.mid(11).toInt();
        else if (a == "--debug") g_debug = true;
        else if (!a.startsWith("--")) cfg.serial = a;
    }
    if (cfg.serial.isEmpty()) {
        qWarning("usage: scrcpy-viewer <serial> [--start-app=+com.pkg] [--new-display=WxH/DPI] [--decorations]");
        return 2;
    }
    QCoreApplication::setOrganizationName("ScrcpyAppTest");
    QCoreApplication::setApplicationName("scrcpy-viewer");
    // Window size to start with: the last size the user chose, else the phone's own screen shape
    // scaled to fit this screen. Always clamped to the screen.
    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    const int maxViewH = qMax(300, avail.height() - 160); // room for title bar, button bar, panels
    const int maxViewW = qMax(300, avail.width() - 40);
    QSize hint = QSettings().value("viewer/size").toSize();
    if (hint.width() < 160 || hint.height() < 160) {
        const double aspect = phoneAspect(cfg);
        const int crop = navCropPx(cfg, displayDpi(cfg.newDisplay.isEmpty() ? QString("x/210") : cfg.newDisplay));
        const int viewH = qMin(maxViewH, 1100);
        hint = QSize(int((viewH + crop) * (aspect > 0 ? aspect : 0.625)), viewH);
        DBG("phone aspect %.3f", aspect);
    }
    hint = QSize(qMin(hint.width(), maxViewW), qMin(hint.height(), maxViewH));
    Viewer w(cfg, hint);
    w.show();
    QTimer::singleShot(250, &w, [&w] { w.begin(); }); // let the window manager settle the size first
    return app.exec();
}

#include "viewer.moc"
