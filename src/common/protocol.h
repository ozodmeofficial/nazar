// Nazar — tarmoq protokoli: portlar va xabar turlari.
// Har bir xabar: [u16 turi][payload]. Boshqaruv xabarlari CBOR xarita sifatida,
// video kadrlar va fayl bo'laklari esa xom binar ko'rinishda yuboriladi.
#pragma once

#include <QByteArray>
#include <QVariantMap>
#include <QtGlobal>

namespace nazar {

constexpr quint16 kAgentPort           = 47800; // TCP: agent tinglaydi
constexpr quint16 kDiscoveryAgentPort  = 47801; // UDP: agent so'rovlarni tinglaydi
constexpr quint16 kDiscoveryMasterPort = 47802; // UDP: ustoz e'lonlarni tinglaydi

constexpr int kMaxFrameBytes = 32 * 1024 * 1024;

enum class Msg : quint16 {
    // Xizmat
    Ping            = 1,
    Pong            = 2,

    // Agent -> ustoz
    AgentInfo       = 10, // {id, host, user, os, ver, macs}
    Status          = 11, // {locked, demo, hand}

    // Ekran oqimi
    StreamStart     = 20, // {maxW, fps, q, credits}
    StreamStop      = 21,
    VideoFrame      = 22, // binar (framecodec)
    FrameAck        = 23,
    RequestKeyframe = 24,

    // Boshqaruv
    Input           = 30, // {t, x, y, b, d, k, m, s}
    Lock            = 40, // {on, text}
    Message         = 41, // {title, text}
    OpenUrl         = 42, // {url}
    RunProgram      = 43, // {program, args}
    Power           = 44, // {action: shutdown|reboot|logoff}
    WakeRelay       = 45, // {macs} — boshqa subnetdagi kompyuterlarni uyg'otish

    // Demo (ustoz ekranini ko'rsatish)
    DemoStart       = 50, // {fullscreen}
    DemoFrame       = 51, // binar (framecodec)
    DemoStop        = 52,
    DemoAck         = 53,

    // Fayl yuborish
    FileBegin       = 60, // {id, name, size}
    FileChunk       = 61, // binar: u32 id + ma'lumot
    FileEnd         = 62, // {id}
    FileResult      = 63, // {id, ok, path, error}

    // Muloqot
    HandRaise       = 70, // {raised}
    Chat            = 71, // {text}
};

QByteArray  encodeMap(const QVariantMap& map);
QVariantMap decodeMap(const QByteArray& data);

// Input xabaridagi "t" maydoni qiymatlari
namespace input {
inline constexpr char MouseMove[]    = "mm";
inline constexpr char MouseDown[]    = "md";
inline constexpr char MouseUp[]      = "mu";
inline constexpr char Wheel[]        = "wh";
inline constexpr char KeyDown[]      = "kd";
inline constexpr char KeyUp[]        = "ku";
} // namespace input

} // namespace nazar
