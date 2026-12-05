#include "common/framecodec.h"

#include <QBuffer>
#include <QDataStream>
#include <QPainter>
#include <QRect>
#include <QVector>

#include <cstring>

namespace nazar {

namespace {
constexpr quint8 kVersion       = 1;
constexpr quint8 kFlagKeyframe  = 0x01;
constexpr quint8 kFormatJpeg    = 0;
constexpr int    kMaxDimension  = 16384;
constexpr double kKeyframeRatio = 0.6; // shundan ko'p bo'lak o'zgarsa — to'liq kadr

struct Rect {
    QRect      rect;
    QByteArray payload;
};

QByteArray serialize(int width, int height, bool keyframe, const QVector<Rect>& rects)
{
    QByteArray out;
    QDataStream ds(&out, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::BigEndian);
    ds << kVersion << quint8(keyframe ? kFlagKeyframe : 0) << quint16(width) << quint16(height)
       << quint16(rects.size());
    for (const Rect& r : rects) {
        ds << quint16(r.rect.x()) << quint16(r.rect.y()) << quint16(r.rect.width())
           << quint16(r.rect.height()) << kFormatJpeg << quint32(r.payload.size());
        ds.writeRawData(r.payload.constData(), static_cast<int>(r.payload.size()));
    }
    return out;
}

QImage normalized(const QImage& image)
{
    if (image.format() == QImage::Format_RGB32)
        return image;
    return image.convertToFormat(QImage::Format_RGB32);
}
} // namespace

// ------------------------------------------------------------------ TileEncoder

TileEncoder::TileEncoder(int quality) : m_quality(qBound(10, quality, 95)) {}

void TileEncoder::setQuality(int quality)
{
    const int q = qBound(10, quality, 95);
    if (q != m_quality) {
        m_quality = q;
        m_prev = QImage(); // keyingi kadr — to'liq
    }
}

void TileEncoder::reset()
{
    m_prev = QImage();
}

QByteArray TileEncoder::compress(const QImage& image, int quality)
{
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPG", quality);
    return out;
}

EncodedFrame TileEncoder::encodeFull(const QImage& source, int quality)
{
    EncodedFrame frame;
    if (source.isNull() || source.width() > kMaxDimension || source.height() > kMaxDimension)
        return frame;
    const QImage image = normalized(source);
    QVector<Rect> rects;
    rects.append({image.rect(), compress(image, quality)});
    frame.data = serialize(image.width(), image.height(), true, rects);
    frame.keyframe = true;
    frame.rects = 1;
    return frame;
}

EncodedFrame TileEncoder::encode(const QImage& source, bool forceKeyframe)
{
    if (source.isNull())
        return {};
    const QImage image = normalized(source);

    if (forceKeyframe || m_prev.isNull() || m_prev.size() != image.size()) {
        m_prev = image;
        return encodeFull(image, m_quality);
    }

    const int w = image.width();
    const int h = image.height();
    const int cols = (w + kTile - 1) / kTile;
    const int rows = (h + kTile - 1) / kTile;

    QVector<QRect> changedRects;
    int changedTiles = 0;
    QVector<bool> changed(cols);

    for (int r = 0; r < rows; ++r) {
        std::fill(changed.begin(), changed.end(), false);
        int changedInRow = 0;
        const int y0 = r * kTile;
        const int y1 = qMin(h, y0 + kTile);
        for (int y = y0; y < y1 && changedInRow < cols; ++y) {
            const uchar* a = image.constScanLine(y);
            const uchar* b = m_prev.constScanLine(y);
            const size_t lineBytes = static_cast<size_t>(w) * 4;
            if (std::memcmp(a, b, lineBytes) == 0)
                continue;
            for (int c = 0; c < cols; ++c) {
                if (changed[c])
                    continue;
                const int x0 = c * kTile;
                const int x1 = qMin(w, x0 + kTile);
                const size_t off = static_cast<size_t>(x0) * 4;
                const size_t len = static_cast<size_t>(x1 - x0) * 4;
                if (std::memcmp(a + off, b + off, len) != 0) {
                    changed[c] = true;
                    ++changedInRow;
                }
            }
        }
        if (changedInRow == 0)
            continue;
        changedTiles += changedInRow;

        // Yonma-yon (bitta bo'shliq bilan ham) o'zgarganlarni birlashtiramiz.
        int c = 0;
        while (c < cols) {
            if (!changed[c]) {
                ++c;
                continue;
            }
            int end = c;
            int next = c + 1;
            while (next < cols) {
                if (changed[next]) {
                    end = next;
                    ++next;
                } else if (next + 1 < cols && changed[next + 1]) {
                    end = next + 1;
                    next += 2;
                } else {
                    break;
                }
            }
            const int x0 = c * kTile;
            const int x1 = qMin(w, (end + 1) * kTile);
            changedRects.append(QRect(x0, y0, x1 - x0, y1 - y0));
            c = end + 1;
        }
    }

    if (changedRects.isEmpty())
        return {}; // hech narsa o'zgarmadi

    if (changedTiles > static_cast<int>(kKeyframeRatio * cols * rows)) {
        m_prev = image;
        return encodeFull(image, m_quality);
    }

    QVector<Rect> rects;
    rects.reserve(changedRects.size());
    for (const QRect& rc : changedRects)
        rects.append({rc, compress(image.copy(rc), m_quality)});

    m_prev = image;
    EncodedFrame frame;
    frame.data = serialize(w, h, false, rects);
    frame.keyframe = false;
    frame.rects = static_cast<int>(rects.size());
    return frame;
}

// ------------------------------------------------------------------ FrameDecoder

bool FrameDecoder::decode(const QByteArray& data)
{
    QDataStream ds(data);
    ds.setByteOrder(QDataStream::BigEndian);
    quint8 version = 0, flags = 0;
    quint16 width = 0, height = 0, count = 0;
    ds >> version >> flags >> width >> height >> count;
    if (ds.status() != QDataStream::Ok || version != kVersion || width == 0 || height == 0)
        return false;

    const bool keyframe = (flags & kFlagKeyframe) != 0;
    const QSize size(width, height);
    if (keyframe || m_image.size() != size) {
        if (!keyframe)
            return false; // delta keldi, lekin asos yo'q -> keyframe so'rash kerak
        m_image = QImage(size, QImage::Format_RGB32);
        m_image.fill(Qt::black);
    }

    QPainter painter(&m_image);
    for (quint16 i = 0; i < count; ++i) {
        quint16 x = 0, y = 0, w = 0, h = 0;
        quint8 format = 0;
        quint32 len = 0;
        ds >> x >> y >> w >> h >> format >> len;
        if (ds.status() != QDataStream::Ok || format != kFormatJpeg)
            return false;
        if (len > static_cast<quint32>(data.size()))
            return false;
        QByteArray payload(static_cast<qsizetype>(len), Qt::Uninitialized);
        if (ds.readRawData(payload.data(), static_cast<int>(len)) != static_cast<int>(len))
            return false;
        const QRect target(x, y, w, h);
        if (!m_image.rect().contains(target))
            return false;
        QImage tile;
        if (!tile.loadFromData(payload, "JPG"))
            return false;
        painter.drawImage(target.topLeft(), tile);
    }
    return true;
}

} // namespace nazar
