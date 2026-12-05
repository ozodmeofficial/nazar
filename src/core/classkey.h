// Nazar — "bitta kalit" formati.
//
// Sinf kaliti = ustoz Ed25519 ochiq kalitining barmoq izi (17 bayt, 136 bit)
//             + 3 baytli nazorat yig'indisi (xato yozilgan kalitni darhol aniqlash uchun).
// Jami 20 bayt -> Crockford Base32 da aniq 32 belgi -> "XXXX-XXXX-...-XXXX" (8 guruh).
//
// Muhim xavfsizlik xususiyati: kalitda MAXFIY narsa yo'q. U faqat "qaysi ustozga
// ishonish kerak"ligini bildiradi. O'quvchi kompyuteridan kalitni o'g'irlagan odam
// baribir ustoz bo'lib ulana olmaydi — buning uchun ustozning Ed25519 maxfiy kaliti kerak,
// u esa faqat ustoz kompyuterida saqlanadi.
#pragma once

#include "core/crypto.h"

#include <optional>
#include <string>

namespace nazar::core::classkey {

constexpr size_t kFingerprintLen = 17;
constexpr size_t kClassIdLen     = 8;

Bytes fingerprint(const Bytes& teacherPub);
bool  matches(const Bytes& fp, const Bytes& teacherPub);

std::string                format(const Bytes& fp);           // "K7QF-92MD-..."
std::optional<Bytes>       parse(const std::string& text);    // nazorat yig'indisi tekshiriladi

// Lokal tarmoqda sinfni tanish uchun (UDP discovery paketlarida ishlatiladi).
Bytes classId(const Bytes& fp);

// Crockford Base32 (I, L, O, U harflarisiz — adashtirmaslik uchun).
std::string                base32Encode(const Bytes& data);
std::optional<Bytes>       base32Decode(const std::string& text, size_t expectedBytes);

} // namespace nazar::core::classkey
