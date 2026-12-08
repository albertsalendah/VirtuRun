#pragma once

#include <QByteArray>
#include <QImage>

struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;

// Decodes the H.264 packets of a scrcpy video stream into images (software, low delay).
// Not thread safe: use it from one thread only.
class H264Decoder
{
public:
    H264Decoder();
    ~H264Decoder();
    H264Decoder(const H264Decoder &) = delete;
    H264Decoder &operator=(const H264Decoder &) = delete;

    // Feeds one packet (SPS/PPS must already be glued in front of the first one).
    // Returns true if a picture came out; the newest one is in `img`.
    bool decode(const QByteArray &data, QImage &img);

private:
    AVCodecContext *m_ctx = nullptr;
    AVPacket *m_pkt = nullptr;
    AVFrame *m_frame = nullptr;
    SwsContext *m_sws = nullptr;
    bool m_ok = false;
};
