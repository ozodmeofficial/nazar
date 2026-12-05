#include "core/classkey.h"

#include <cctype>

namespace nazar::core::classkey {

namespace {
const char* kAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr size_t kChecksumLen = 3;

int symbolValue(char ch)
{
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    switch (c) {
    case 'O': return 0;
    case 'I':
    case 'L': return 1;
    default: break;
    }
    for (int i = 0; i < 32; ++i)
        if (kAlphabet[i] == c)
            return i;
    return -1;
}

Bytes checksum(const Bytes& fp)
{
    Bytes in = toBytes("nazar-classkey-v1");
    append(in, fp);
    return slice(sha256(in), 0, kChecksumLen);
}
} // namespace

Bytes fingerprint(const Bytes& teacherPub)
{
    Bytes in = toBytes("nazar-teacher-v1");
    append(in, teacherPub);
    return slice(sha256(in), 0, kFingerprintLen);
}

bool matches(const Bytes& fp, const Bytes& teacherPub)
{
    return teacherPub.size() == 32 && constantTimeEqual(fingerprint(teacherPub), fp);
}

std::string base32Encode(const Bytes& data)
{
    std::string out;
    uint32_t buffer = 0;
    int bits = 0;
    for (uint8_t byte : data) {
        buffer = (buffer << 8) | byte;
        bits += 8;
        while (bits >= 5) {
            out.push_back(kAlphabet[(buffer >> (bits - 5)) & 0x1f]);
            bits -= 5;
        }
    }
    if (bits > 0)
        out.push_back(kAlphabet[(buffer << (5 - bits)) & 0x1f]);
    return out;
}

std::optional<Bytes> base32Decode(const std::string& text, size_t expectedBytes)
{
    Bytes out;
    uint32_t buffer = 0;
    int bits = 0;
    for (char ch : text) {
        if (ch == '-' || ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r')
            continue;
        const int v = symbolValue(ch);
        if (v < 0)
            return std::nullopt;
        buffer = (buffer << 5) | static_cast<uint32_t>(v);
        bits += 5;
        if (bits >= 8) {
            out.push_back(static_cast<uint8_t>((buffer >> (bits - 8)) & 0xff));
            bits -= 8;
        }
        if (out.size() > expectedBytes)
            return std::nullopt;
    }
    if (out.size() != expectedBytes)
        return std::nullopt;
    // Ortib qolgan bitlar nol bo'lishi shart (kanonik shakl).
    if (bits > 0 && (buffer & ((1u << bits) - 1)) != 0)
        return std::nullopt;
    return out;
}

std::string format(const Bytes& fp)
{
    if (fp.size() != kFingerprintLen)
        return {};
    Bytes raw = fp;
    append(raw, checksum(fp));
    const std::string s = base32Encode(raw); // 32 belgi
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i > 0 && i % 4 == 0)
            out.push_back('-');
        out.push_back(s[i]);
    }
    return out;
}

std::optional<Bytes> parse(const std::string& text)
{
    auto raw = base32Decode(text, kFingerprintLen + kChecksumLen);
    if (!raw)
        return std::nullopt;
    Bytes fp = slice(*raw, 0, kFingerprintLen);
    Bytes sum = slice(*raw, kFingerprintLen, kChecksumLen);
    if (!constantTimeEqual(sum, checksum(fp)))
        return std::nullopt;
    return fp;
}

Bytes classId(const Bytes& fp)
{
    Bytes in = toBytes("nazar-discovery-v1");
    append(in, fp);
    return slice(sha256(in), 0, kClassIdLen);
}

} // namespace nazar::core::classkey
