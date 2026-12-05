// Nazar — core kriptografiya (OpenSSL 3 ustida yupqa qatlam).
// Bu qatlam Qt'ga bog'liq emas, shuning uchun alohida test qilinadi.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nazar::core {

using Bytes = std::vector<uint8_t>;

Bytes toBytes(const std::string& s);
void  append(Bytes& dst, const Bytes& src);
void  append(Bytes& dst, const std::string& src);
Bytes slice(const Bytes& src, size_t offset, size_t len);
std::string toHex(const Bytes& b);

// Kriptografik tasodifiy baytlar. Xatoda std::runtime_error.
Bytes randomBytes(size_t n);

Bytes sha256(const Bytes& data);
bool  constantTimeEqual(const Bytes& a, const Bytes& b);
void  secureWipe(Bytes& b);

struct KeyPair {
    Bytes secret; // 32 bayt (Ed25519 uchun — seed)
    Bytes pub;    // 32 bayt
};

// Ed25519 — uzoq muddatli identifikatsiya (ustoz va har bir agent).
KeyPair ed25519Generate();
bool    ed25519PublicFromSeed(const Bytes& seed, Bytes& pubOut);
Bytes   ed25519Sign(const Bytes& seed, const Bytes& msg);          // xatoda bo'sh
bool    ed25519Verify(const Bytes& pub, const Bytes& msg, const Bytes& sig);

// X25519 — har bir ulanish uchun vaqtinchalik (ephemeral) kalit almashinuvi.
KeyPair x25519Generate();
Bytes   x25519Shared(const Bytes& secret, const Bytes& peerPub);  // xatoda bo'sh

Bytes hkdfSha256(const Bytes& salt, const Bytes& ikm, const std::string& info, size_t len);

// ChaCha20-Poly1305. out = shifrmatn || 16 baytli teg.
constexpr size_t kAeadKeyLen   = 32;
constexpr size_t kAeadNonceLen = 12;
constexpr size_t kAeadTagLen   = 16;
bool aeadSeal(const Bytes& key, const uint8_t nonce[kAeadNonceLen],
              const uint8_t* plaintext, size_t len, Bytes& out);
bool aeadOpen(const Bytes& key, const uint8_t nonce[kAeadNonceLen],
              const uint8_t* ciphertext, size_t len, Bytes& out);

} // namespace nazar::core
