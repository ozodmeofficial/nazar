// Nazar — ekran kadrlarini kodlash (MVP kodek).
//
// Ekran 64x64 bo'laklarga (tile) bo'linadi va faqat O'ZGARGAN bo'laklar JPEG
// qilib yuboriladi. Bir qatordagi yonma-yon o'zgargan bo'laklar bitta to'rtburchakka
// birlashtiriladi (JPEG sarlavhasi xarajatini kamaytirish uchun). Ekranning katta
// qismi o'zgargan bo'lsa — butun kadr bitta JPEG (keyframe) sifatida yuboriladi.
//
// Keyingi bosqich: IVideoEncoder orqali apparat H.264/HEVC (NVENC/QSV/AMF/VA-API).
//
// Binar format (big-endian):
//   u8 version(1) | u8 flags(bit0 = keyframe) | u16 width | u16 height | u16 rectCount
//   rect: u16 x | u16 y | u16 w | u16 h | u8 format(0 = JPEG) | u32 len | len bayt
#pragma once

#include <QByteArray>
#include <QImage>

namespace nazar {

struct EncodedFrame {
    QByteArray data;
    bool       keyframe = false;
    int        rects = 0;
    bool       isEmpty() const { return rects == 0; }
};

class TileEncoder {
public:
    explicit TileEncoder(int quality = 70);

    void setQuality(int quality);
    int  quality() const { return m_quality; }
    void reset();

    // Oldingi kadrga nisbatan farqni kodlaydi. forceKeyframe — to'liq kadr.
    EncodedFrame encode(const QImage& image, bool forceKeyframe = false);

    // Holatsiz to'liq kadr (demo rejimida orqada qolgan qabul qiluvchilar uchun).
    static EncodedFrame encodeFull(const QImage& image, int quality);

    static constexpr int kTile = 64;

private:
    static QByteArray compress(const QImage& image, int quality);

    QImage m_prev;
    int    m_quality;
};

class FrameDecoder {
public:
    // false — kadr buzilgan yoki keyframe kerak (masalan, delta keldi, lekin rasm hali yo'q).
    bool decode(const QByteArray& data);
    const QImage& image() const { return m_image; }
    void reset() { m_image = QImage(); }

private:
    QImage m_image;
};

} // namespace nazar
