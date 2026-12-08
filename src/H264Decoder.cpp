#include "H264Decoder.h"

#include <QDebug>

#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

H264Decoder::H264Decoder()
{
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!codec)
        return;
    m_ctx = avcodec_alloc_context3(codec);
    m_ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    m_ctx->thread_count = 1; // frame threads would add latency
    m_ok = avcodec_open2(m_ctx, codec, nullptr) == 0;
    m_pkt = av_packet_alloc();
    m_frame = av_frame_alloc();
}

H264Decoder::~H264Decoder()
{
    sws_freeContext(m_sws);
    av_frame_free(&m_frame);
    av_packet_free(&m_pkt);
    avcodec_free_context(&m_ctx);
}

bool H264Decoder::decode(const QByteArray &data, QImage &img)
{
    if (!m_ok || av_new_packet(m_pkt, data.size()) < 0)
        return false;
    std::memcpy(m_pkt->data, data.constData(), size_t(data.size()));
    const int r = avcodec_send_packet(m_ctx, m_pkt);
    av_packet_unref(m_pkt);
    if (r < 0) {
        char err[128];
        av_strerror(r, err, sizeof err);
        qDebug("decoder: send_packet failed (%d): %s", r, err);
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
        for (size_t i = 0, n = size_t(w) * size_t(h); i < n; ++i)
            px[i] |= 0xFF000000u;
        img = QImage(buf, w, h, stride, QImage::Format_RGB32,
                     [](void *p) { delete[] static_cast<uchar *>(p); }, buf);
        got = true;
    }
    return got;
}
