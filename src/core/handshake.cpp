#include "core/handshake.h"

#include <cstring>

namespace nazar::core {

namespace {
const char kMagic[4] = {'N', 'Z', 'R', '1'};

bool hasHeader(const Bytes& m, uint8_t type)
{
    return m.size() >= 5 && std::memcmp(m.data(), kMagic, 4) == 0 && m[4] == type;
}

Bytes header(uint8_t type)
{
    Bytes b(kMagic, kMagic + 4);
    b.push_back(type);
    return b;
}
} // namespace

Handshake::Handshake(Role role, const KeyPair& identity)
    : m_role(role), m_identity(identity)
{
    m_ephemeral = x25519Generate();
}

bool Handshake::fail(const std::string& why)
{
    m_failed = true;
    m_done = false;
    m_error = why;
    secureWipe(m_ephemeral.secret);
    secureWipe(m_txKey);
    secureWipe(m_rxKey);
    return false;
}

Bytes Handshake::transcriptHash(const char* label, const Bytes& m2Part) const
{
    Bytes t = toBytes(std::string("nazar-hs-v1/") + label);
    append(t, m_m1);
    append(t, m2Part);
    return sha256(t);
}

bool Handshake::deriveKeys()
{
    Bytes shared = x25519Shared(m_ephemeral.secret, m_peerEphemeral);
    if (shared.empty())
        return fail("X25519 xatosi");
    const Bytes salt = transcriptHash("keys", m_m2);
    Bytes i2r = hkdfSha256(salt, shared, "nazar i2r", kAeadKeyLen);
    Bytes r2i = hkdfSha256(salt, shared, "nazar r2i", kAeadKeyLen);
    secureWipe(shared);
    secureWipe(m_ephemeral.secret);
    if (i2r.empty() || r2i.empty())
        return fail("HKDF xatosi");
    if (m_role == Role::Initiator) {
        m_txKey = std::move(i2r);
        m_rxKey = std::move(r2i);
    } else {
        m_txKey = std::move(r2i);
        m_rxKey = std::move(i2r);
    }
    return true;
}

// ------------------------------------------------------------ Initiator

Bytes Handshake::createM1()
{
    if (m_role != Role::Initiator || m_step != 0 || m_failed)
        return {};
    m_m1 = header(0x01);
    append(m_m1, m_ephemeral.pub);
    append(m_m1, m_identity.pub);
    append(m_m1, randomBytes(16));
    m_step = 1;
    return m_m1;
}

std::optional<Bytes> Handshake::processM2(const Bytes& m2)
{
    if (m_role != Role::Initiator || m_step != 1 || m_failed) {
        fail("kutilmagan M2");
        return std::nullopt;
    }
    if (m2.size() != kM2Len || !hasHeader(m2, 0x02)) {
        fail("M2 formati noto'g'ri");
        return std::nullopt;
    }
    m_peerEphemeral = slice(m2, 5, 32);
    m_peerStatic    = slice(m2, 37, 32);
    const Bytes body = slice(m2, 0, kM2Len - 64);
    const Bytes sig  = slice(m2, kM2Len - 64, 64);

    if (!ed25519Verify(m_peerStatic, transcriptHash("m2", body), sig)) {
        fail("agent imzosi noto'g'ri");
        return std::nullopt;
    }
    m_m2 = m2;
    if (!deriveKeys())
        return std::nullopt;

    Bytes m3 = header(0x03);
    const Bytes mySig = ed25519Sign(m_identity.secret, transcriptHash("m3", m_m2));
    if (mySig.empty()) {
        fail("imzolab bo'lmadi");
        return std::nullopt;
    }
    append(m3, mySig);
    m_step = 2;
    m_done = true;
    return m3;
}

// ------------------------------------------------------------ Responder

std::optional<Bytes> Handshake::processM1(const Bytes& m1)
{
    if (m_role != Role::Responder || m_step != 0 || m_failed) {
        fail("kutilmagan M1");
        return std::nullopt;
    }
    if (m1.size() != kM1Len || !hasHeader(m1, 0x01)) {
        fail("M1 formati noto'g'ri");
        return std::nullopt;
    }
    m_m1 = m1;
    m_peerEphemeral = slice(m1, 5, 32);
    m_peerStatic    = slice(m1, 37, 32);

    Bytes m2 = header(0x02);
    append(m2, m_ephemeral.pub);
    append(m2, m_identity.pub);
    append(m2, randomBytes(16));
    const Bytes sig = ed25519Sign(m_identity.secret, transcriptHash("m2", m2));
    if (sig.empty()) {
        fail("imzolab bo'lmadi");
        return std::nullopt;
    }
    append(m2, sig);
    m_m2 = m2;
    if (!deriveKeys())
        return std::nullopt;
    m_step = 1;
    return m2;
}

bool Handshake::processM3(const Bytes& m3)
{
    if (m_role != Role::Responder || m_step != 1 || m_failed)
        return fail("kutilmagan M3");
    if (m3.size() != kM3Len || !hasHeader(m3, 0x03))
        return fail("M3 formati noto'g'ri");
    const Bytes sig = slice(m3, 5, 64);
    if (!ed25519Verify(m_peerStatic, transcriptHash("m3", m_m2), sig))
        return fail("ustoz imzosi noto'g'ri");
    m_step = 2;
    m_done = true;
    return true;
}

} // namespace nazar::core
