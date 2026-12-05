// Nazar — o'zaro autentifikatsiyalangan kalit almashinuvi (SIGMA uslubida).
//
//   M1  I -> R :  "NZR1" | 0x01 | eI | SI | nI
//   M2  R -> I :  "NZR1" | 0x02 | eR | SR | nR | Sig_R( H("m2" | M1 | M2') )
//   M3  I -> R :  "NZR1" | 0x03 | Sig_I( H("m3" | M1 | M2) )
//
//   e*  — X25519 vaqtinchalik ochiq kalitlar (har ulanishda yangi -> forward secrecy)
//   S*  — Ed25519 doimiy ochiq kalitlar (identifikatsiya)
//   n*  — 16 baytli tasodifiy nonce
//   kalitlar = HKDF(salt = H("keys" | M1 | M2), ikm = X25519(eI, eR))
//
// I (initiator) — ustoz (master), R (responder) — o'quvchi (agent).
// Agent ustozni sinf kaliti barmoq izi orqali tekshiradi (classkey::matches),
// ustoz esa agentni birinchi ulanishda eslab qoladi (TOFU).
#pragma once

#include "core/crypto.h"

#include <optional>
#include <string>

namespace nazar::core {

class Handshake {
public:
    enum class Role { Initiator, Responder };

    Handshake(Role role, const KeyPair& identity);

    // Initiator
    Bytes                createM1();
    std::optional<Bytes> processM2(const Bytes& m2); // muvaffaqiyatda M3 qaytaradi

    // Responder
    std::optional<Bytes> processM1(const Bytes& m1); // muvaffaqiyatda M2 qaytaradi
    bool                 processM3(const Bytes& m3);

    bool               done() const { return m_done; }
    Role               role() const { return m_role; }
    const Bytes&       peerStatic() const { return m_peerStatic; }
    const Bytes&       txKey() const { return m_txKey; }
    const Bytes&       rxKey() const { return m_rxKey; }
    const std::string& error() const { return m_error; }

    static constexpr size_t kM1Len = 4 + 1 + 32 + 32 + 16;
    static constexpr size_t kM2Len = kM1Len + 64;
    static constexpr size_t kM3Len = 4 + 1 + 64;

private:
    bool fail(const std::string& why);
    bool deriveKeys();
    Bytes transcriptHash(const char* label, const Bytes& m2Part) const;

    Role    m_role;
    KeyPair m_identity;
    KeyPair m_ephemeral;
    Bytes   m_m1, m_m2;
    Bytes   m_peerStatic, m_peerEphemeral;
    Bytes   m_txKey, m_rxKey;
    bool    m_done = false;
    bool    m_failed = false;
    int     m_step = 0;
    std::string m_error;
};

} // namespace nazar::core
