// Nazar — handshake'dan keyingi shifrlangan kanal.
// Har bir yo'nalish o'z kaliti va 64-bitli hisoblagichiga ega (nonce = 0000 | counter LE).
// TCP tartibni kafolatlagani uchun qabul qilish hisoblagichi qat'iy ketma-ket:
// takrorlangan (replay), tashlab ketilgan yoki o'zgartirilgan paket rad etiladi.
#pragma once

#include "core/crypto.h"

namespace nazar::core {

class SecureChannel {
public:
    SecureChannel() = default;
    SecureChannel(Bytes txKey, Bytes rxKey);
    ~SecureChannel();

    SecureChannel(const SecureChannel&) = delete;
    SecureChannel& operator=(const SecureChannel&) = delete;
    SecureChannel(SecureChannel&& other) noexcept;
    SecureChannel& operator=(SecureChannel&& other) noexcept;

    bool valid() const { return m_tx.size() == kAeadKeyLen && m_rx.size() == kAeadKeyLen; }
    bool seal(const uint8_t* data, size_t len, Bytes& out);
    bool open(const uint8_t* data, size_t len, Bytes& out);

    static constexpr size_t kOverhead = kAeadTagLen;

private:
    static void makeNonce(uint64_t counter, uint8_t nonce[kAeadNonceLen]);

    Bytes    m_tx, m_rx;
    uint64_t m_txCounter = 0;
    uint64_t m_rxCounter = 0;
    bool     m_broken = false;
};

} // namespace nazar::core
