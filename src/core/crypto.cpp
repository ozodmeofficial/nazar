#include "core/crypto.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>

#include <climits>
#include <memory>
#include <stdexcept>

namespace nazar::core {

namespace {

struct PkeyDel      { void operator()(EVP_PKEY* p) const       { EVP_PKEY_free(p); } };
struct PkeyCtxDel   { void operator()(EVP_PKEY_CTX* p) const   { EVP_PKEY_CTX_free(p); } };
struct MdCtxDel     { void operator()(EVP_MD_CTX* p) const     { EVP_MD_CTX_free(p); } };
struct CipherCtxDel { void operator()(EVP_CIPHER_CTX* p) const { EVP_CIPHER_CTX_free(p); } };

using PkeyPtr      = std::unique_ptr<EVP_PKEY, PkeyDel>;
using PkeyCtxPtr   = std::unique_ptr<EVP_PKEY_CTX, PkeyCtxDel>;
using MdCtxPtr     = std::unique_ptr<EVP_MD_CTX, MdCtxDel>;
using CipherCtxPtr = std::unique_ptr<EVP_CIPHER_CTX, CipherCtxDel>;

const uint8_t kEmpty[1] = {0};
inline const uint8_t* ptrOf(const Bytes& b) { return b.empty() ? kEmpty : b.data(); }

KeyPair generateRaw(int type)
{
    PkeyCtxPtr ctx(EVP_PKEY_CTX_new_id(type, nullptr));
    EVP_PKEY* raw = nullptr;
    if (!ctx || EVP_PKEY_keygen_init(ctx.get()) <= 0 || EVP_PKEY_keygen(ctx.get(), &raw) <= 0)
        throw std::runtime_error("kalit yaratib bo'lmadi");
    PkeyPtr key(raw);

    KeyPair kp;
    kp.secret.resize(32);
    kp.pub.resize(32);
    size_t len = 32;
    if (EVP_PKEY_get_raw_private_key(key.get(), kp.secret.data(), &len) <= 0 || len != 32)
        throw std::runtime_error("maxfiy kalitni olib bo'lmadi");
    len = 32;
    if (EVP_PKEY_get_raw_public_key(key.get(), kp.pub.data(), &len) <= 0 || len != 32)
        throw std::runtime_error("ochiq kalitni olib bo'lmadi");
    return kp;
}

} // namespace

Bytes toBytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

void append(Bytes& dst, const Bytes& src) { dst.insert(dst.end(), src.begin(), src.end()); }

void append(Bytes& dst, const std::string& src) { dst.insert(dst.end(), src.begin(), src.end()); }

Bytes slice(const Bytes& src, size_t offset, size_t len)
{
    if (offset > src.size() || len > src.size() - offset)
        return {};
    return Bytes(src.begin() + static_cast<std::ptrdiff_t>(offset),
                 src.begin() + static_cast<std::ptrdiff_t>(offset + len));
}

std::string toHex(const Bytes& b)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(b.size() * 2);
    for (uint8_t v : b) {
        out.push_back(digits[v >> 4]);
        out.push_back(digits[v & 0x0f]);
    }
    return out;
}

Bytes randomBytes(size_t n)
{
    Bytes out(n);
    if (n > 0 && RAND_bytes(out.data(), static_cast<int>(n)) != 1)
        throw std::runtime_error("RAND_bytes xatosi");
    return out;
}

Bytes sha256(const Bytes& data)
{
    Bytes out(32);
    unsigned int len = 0;
    if (EVP_Digest(ptrOf(data), data.size(), out.data(), &len, EVP_sha256(), nullptr) != 1 || len != 32)
        throw std::runtime_error("SHA-256 xatosi");
    return out;
}

bool constantTimeEqual(const Bytes& a, const Bytes& b)
{
    if (a.size() != b.size())
        return false;
    if (a.empty())
        return true;
    return CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0;
}

void secureWipe(Bytes& b)
{
    if (!b.empty())
        OPENSSL_cleanse(b.data(), b.size());
    b.clear();
}

// ---------------------------------------------------------------- Ed25519

KeyPair ed25519Generate() { return generateRaw(EVP_PKEY_ED25519); }

bool ed25519PublicFromSeed(const Bytes& seed, Bytes& pubOut)
{
    if (seed.size() != 32)
        return false;
    PkeyPtr key(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, seed.data(), seed.size()));
    if (!key)
        return false;
    pubOut.resize(32);
    size_t len = 32;
    return EVP_PKEY_get_raw_public_key(key.get(), pubOut.data(), &len) > 0 && len == 32;
}

Bytes ed25519Sign(const Bytes& seed, const Bytes& msg)
{
    if (seed.size() != 32)
        return {};
    PkeyPtr key(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, seed.data(), seed.size()));
    MdCtxPtr md(EVP_MD_CTX_new());
    if (!key || !md || EVP_DigestSignInit(md.get(), nullptr, nullptr, nullptr, key.get()) <= 0)
        return {};
    Bytes sig(64);
    size_t sigLen = sig.size();
    if (EVP_DigestSign(md.get(), sig.data(), &sigLen, ptrOf(msg), msg.size()) <= 0 || sigLen != 64)
        return {};
    return sig;
}

bool ed25519Verify(const Bytes& pub, const Bytes& msg, const Bytes& sig)
{
    if (pub.size() != 32 || sig.size() != 64)
        return false;
    PkeyPtr key(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, pub.data(), pub.size()));
    MdCtxPtr md(EVP_MD_CTX_new());
    if (!key || !md || EVP_DigestVerifyInit(md.get(), nullptr, nullptr, nullptr, key.get()) <= 0)
        return false;
    return EVP_DigestVerify(md.get(), sig.data(), sig.size(), ptrOf(msg), msg.size()) == 1;
}

// ---------------------------------------------------------------- X25519

KeyPair x25519Generate() { return generateRaw(EVP_PKEY_X25519); }

Bytes x25519Shared(const Bytes& secret, const Bytes& peerPub)
{
    if (secret.size() != 32 || peerPub.size() != 32)
        return {};
    PkeyPtr priv(EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, secret.data(), secret.size()));
    PkeyPtr peer(EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, peerPub.data(), peerPub.size()));
    if (!priv || !peer)
        return {};
    PkeyCtxPtr ctx(EVP_PKEY_CTX_new(priv.get(), nullptr));
    if (!ctx || EVP_PKEY_derive_init(ctx.get()) <= 0 || EVP_PKEY_derive_set_peer(ctx.get(), peer.get()) <= 0)
        return {};
    Bytes out(32);
    size_t len = out.size();
    if (EVP_PKEY_derive(ctx.get(), out.data(), &len) <= 0 || len != 32)
        return {};
    // Past tartibli nuqtalardan himoya: hammasi nol bo'lsa — rad etamiz.
    uint8_t acc = 0;
    for (uint8_t v : out)
        acc |= v;
    if (acc == 0)
        return {};
    return out;
}

// ---------------------------------------------------------------- HKDF

Bytes hkdfSha256(const Bytes& salt, const Bytes& ikm, const std::string& info, size_t len)
{
    if (salt.empty() || ikm.empty() || len == 0 || len > 255 * 32)
        return {};
    PkeyCtxPtr ctx(EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr));
    if (!ctx || EVP_PKEY_derive_init(ctx.get()) <= 0
        || EVP_PKEY_CTX_set_hkdf_md(ctx.get(), EVP_sha256()) <= 0
        || EVP_PKEY_CTX_set1_hkdf_salt(ctx.get(), salt.data(), static_cast<int>(salt.size())) <= 0
        || EVP_PKEY_CTX_set1_hkdf_key(ctx.get(), ikm.data(), static_cast<int>(ikm.size())) <= 0
        || EVP_PKEY_CTX_add1_hkdf_info(ctx.get(), reinterpret_cast<const unsigned char*>(info.data()),
                                       static_cast<int>(info.size())) <= 0)
        return {};
    Bytes out(len);
    size_t outLen = len;
    if (EVP_PKEY_derive(ctx.get(), out.data(), &outLen) <= 0 || outLen != len)
        return {};
    return out;
}

// ---------------------------------------------------------------- AEAD

bool aeadSeal(const Bytes& key, const uint8_t nonce[kAeadNonceLen],
              const uint8_t* plaintext, size_t len, Bytes& out)
{
    if (key.size() != kAeadKeyLen || len > static_cast<size_t>(INT_MAX) - kAeadTagLen)
        return false;
    CipherCtxPtr c(EVP_CIPHER_CTX_new());
    if (!c || EVP_EncryptInit_ex(c.get(), EVP_chacha20_poly1305(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(kAeadNonceLen), nullptr) != 1
        || EVP_EncryptInit_ex(c.get(), nullptr, nullptr, key.data(), nonce) != 1)
        return false;

    out.resize(len + kAeadTagLen);
    int outLen = 0;
    if (len > 0 && EVP_EncryptUpdate(c.get(), out.data(), &outLen, plaintext, static_cast<int>(len)) != 1)
        return false;
    int finLen = 0;
    if (EVP_EncryptFinal_ex(c.get(), out.data() + outLen, &finLen) != 1)
        return false;
    if (static_cast<size_t>(outLen + finLen) != len)
        return false;
    return EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_AEAD_GET_TAG, static_cast<int>(kAeadTagLen), out.data() + len) == 1;
}

bool aeadOpen(const Bytes& key, const uint8_t nonce[kAeadNonceLen],
              const uint8_t* ciphertext, size_t len, Bytes& out)
{
    if (key.size() != kAeadKeyLen || len < kAeadTagLen || len > static_cast<size_t>(INT_MAX))
        return false;
    const size_t ctLen = len - kAeadTagLen;
    CipherCtxPtr c(EVP_CIPHER_CTX_new());
    if (!c || EVP_DecryptInit_ex(c.get(), EVP_chacha20_poly1305(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(kAeadNonceLen), nullptr) != 1
        || EVP_DecryptInit_ex(c.get(), nullptr, nullptr, key.data(), nonce) != 1)
        return false;

    out.resize(ctLen);
    int outLen = 0;
    if (ctLen > 0 && EVP_DecryptUpdate(c.get(), out.data(), &outLen, ciphertext, static_cast<int>(ctLen)) != 1) {
        out.clear();
        return false;
    }
    uint8_t tag[kAeadTagLen];
    std::copy(ciphertext + ctLen, ciphertext + len, tag);
    if (EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_AEAD_SET_TAG, static_cast<int>(kAeadTagLen), tag) != 1) {
        out.clear();
        return false;
    }
    int finLen = 0;
    if (EVP_DecryptFinal_ex(c.get(), out.data() + outLen, &finLen) != 1) {
        OPENSSL_cleanse(out.data(), out.size());
        out.clear();
        return false;
    }
    return true;
}

} // namespace nazar::core
