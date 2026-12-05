// Nazar core testlari — Qt'siz, faqat OpenSSL bilan ishlaydi.
#include "core/classkey.h"
#include "core/crypto.h"
#include "core/handshake.h"
#include "core/securechannel.h"

#include <cstdio>
#include <string>

using namespace nazar::core;

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (cond) {                                                              \
            ++g_passed;                                                          \
        } else {                                                                 \
            ++g_failed;                                                          \
            std::printf("  XATO: %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
        }                                                                        \
    } while (0)

struct Pair {
    Handshake master;
    Handshake agent;
};

static bool runHandshake(Handshake& m, Handshake& a)
{
    const Bytes m1 = m.createM1();
    auto m2 = a.processM1(m1);
    if (!m2) return false;
    auto m3 = m.processM2(*m2);
    if (!m3) return false;
    return a.processM3(*m3);
}

static void testCrypto()
{
    std::printf("[crypto]\n");
    CHECK(sha256(toBytes("abc")).size() == 32);
    CHECK(toHex(sha256(toBytes("abc"))) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    const KeyPair kp = ed25519Generate();
    Bytes pub;
    CHECK(ed25519PublicFromSeed(kp.secret, pub));
    CHECK(pub == kp.pub);
    const Bytes msg = toBytes("salom dunyo");
    const Bytes sig = ed25519Sign(kp.secret, msg);
    CHECK(sig.size() == 64);
    CHECK(ed25519Verify(kp.pub, msg, sig));
    Bytes badMsg = msg;
    badMsg[0] ^= 1;
    CHECK(!ed25519Verify(kp.pub, badMsg, sig));

    const KeyPair a = x25519Generate(), b = x25519Generate();
    const Bytes s1 = x25519Shared(a.secret, b.pub);
    const Bytes s2 = x25519Shared(b.secret, a.pub);
    CHECK(!s1.empty() && s1 == s2);
    CHECK(x25519Shared(a.secret, Bytes(32, 0)).empty()); // past tartibli nuqta

    const Bytes key = randomBytes(32);
    uint8_t nonce[12] = {};
    Bytes ct, pt;
    CHECK(aeadSeal(key, nonce, msg.data(), msg.size(), ct));
    CHECK(ct.size() == msg.size() + 16);
    CHECK(aeadOpen(key, nonce, ct.data(), ct.size(), pt) && pt == msg);
    ct[3] ^= 0x80;
    CHECK(!aeadOpen(key, nonce, ct.data(), ct.size(), pt));
    Bytes emptyCt;
    CHECK(aeadSeal(key, nonce, nullptr, 0, emptyCt) && emptyCt.size() == 16);
    CHECK(aeadOpen(key, nonce, emptyCt.data(), emptyCt.size(), pt) && pt.empty());
}

static void testClassKey()
{
    std::printf("[classkey]\n");
    const KeyPair teacher = ed25519Generate();
    const Bytes fp = classkey::fingerprint(teacher.pub);
    CHECK(fp.size() == classkey::kFingerprintLen);

    const std::string key = classkey::format(fp);
    std::printf("  namuna kalit: %s\n", key.c_str());
    CHECK(key.size() == 39); // 32 belgi + 7 chiziqcha

    auto parsed = classkey::parse(key);
    CHECK(parsed && *parsed == fp);
    CHECK(classkey::matches(*parsed, teacher.pub));
    CHECK(!classkey::matches(*parsed, ed25519Generate().pub));

    // Kichik harf, bo'sh joy, chiziqchasiz — baribir qabul qilinadi
    std::string relaxed;
    for (char c : key)
        if (c != '-') relaxed.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    relaxed.insert(8, " ");
    auto parsed2 = classkey::parse(relaxed);
    CHECK(parsed2 && *parsed2 == fp);

    // Bitta belgi xato yozilsa — nazorat yig'indisi ushlaydi
    std::string typo = key;
    typo[0] = (typo[0] == 'A') ? 'B' : 'A';
    CHECK(!classkey::parse(typo));
    CHECK(!classkey::parse("salom"));
    CHECK(!classkey::parse(key + "A"));
    CHECK(!classkey::parse("UUUU-UUUU-UUUU-UUUU-UUUU-UUUU-UUUU-UUUU"));

    CHECK(classkey::classId(fp).size() == classkey::kClassIdLen);

    // Base32 aylanma test
    for (size_t n = 1; n < 40; ++n) {
        const Bytes data = randomBytes(n);
        auto back = classkey::base32Decode(classkey::base32Encode(data), n);
        CHECK(back && *back == data);
    }
}

static void testHandshake()
{
    std::printf("[handshake]\n");
    const KeyPair teacher = ed25519Generate();
    const KeyPair agentId = ed25519Generate();

    // 1) Oddiy muvaffaqiyatli holat
    {
        Handshake m(Handshake::Role::Initiator, teacher);
        Handshake a(Handshake::Role::Responder, agentId);
        CHECK(runHandshake(m, a));
        CHECK(m.done() && a.done());
        CHECK(m.txKey() == a.rxKey());
        CHECK(m.rxKey() == a.txKey());
        CHECK(m.txKey() != m.rxKey());
        CHECK(m.peerStatic() == agentId.pub);
        CHECK(a.peerStatic() == teacher.pub);
        // Agent tomoni: ustozni sinf kaliti orqali tanish
        CHECK(classkey::matches(classkey::fingerprint(teacher.pub), a.peerStatic()));
    }
    // 2) Boshqa "ustoz" — handshake o'tadi, lekin sinf kaliti mos kelmaydi -> agent rad etadi
    {
        const KeyPair impostor = ed25519Generate();
        Handshake m(Handshake::Role::Initiator, impostor);
        Handshake a(Handshake::Role::Responder, agentId);
        CHECK(runHandshake(m, a));
        CHECK(!classkey::matches(classkey::fingerprint(teacher.pub), a.peerStatic()));
    }
    // 3) MITM: M2 dagi vaqtinchalik kalitni almashtirish -> imzo buziladi
    {
        Handshake m(Handshake::Role::Initiator, teacher);
        Handshake a(Handshake::Role::Responder, agentId);
        auto m2 = a.processM1(m.createM1());
        CHECK(m2.has_value());
        Bytes evil = *m2;
        const KeyPair mitm = x25519Generate();
        std::copy(mitm.pub.begin(), mitm.pub.end(), evil.begin() + 5);
        CHECK(!m.processM2(evil));
        CHECK(!m.error().empty());
    }
    // 4) M3 o'zgartirilsa — agent rad etadi
    {
        Handshake m(Handshake::Role::Initiator, teacher);
        Handshake a(Handshake::Role::Responder, agentId);
        auto m2 = a.processM1(m.createM1());
        auto m3 = m.processM2(*m2);
        CHECK(m3.has_value());
        Bytes bad = *m3;
        bad[20] ^= 1;
        CHECK(!a.processM3(bad));
        CHECK(!a.done());
    }
    // 5) M1 o'zgartirilsa (statik kalit almashtirildi) — M3 imzosi mos kelmaydi
    {
        Handshake m(Handshake::Role::Initiator, teacher);
        Handshake a(Handshake::Role::Responder, agentId);
        Bytes m1 = m.createM1();
        const KeyPair other = ed25519Generate();
        std::copy(other.pub.begin(), other.pub.end(), m1.begin() + 37);
        auto m2 = a.processM1(m1);
        CHECK(m2.has_value());
        CHECK(!m.processM2(*m2)); // transcript farq qiladi -> agent imzosi mos emas
    }
    // 6) Noto'g'ri uzunliklar
    {
        Handshake a(Handshake::Role::Responder, agentId);
        CHECK(!a.processM1(toBytes("NZR1")));
        Handshake m(Handshake::Role::Initiator, teacher);
        m.createM1();
        CHECK(!m.processM2(Bytes(10, 0)));
    }
}

static void testSecureChannel()
{
    std::printf("[securechannel]\n");
    const KeyPair teacher = ed25519Generate();
    const KeyPair agentId = ed25519Generate();
    Handshake m(Handshake::Role::Initiator, teacher);
    Handshake a(Handshake::Role::Responder, agentId);
    CHECK(runHandshake(m, a));

    SecureChannel cm(m.txKey(), m.rxKey());
    SecureChannel ca(a.txKey(), a.rxKey());

    Bytes wire, out;
    for (int i = 0; i < 100; ++i) {
        const Bytes msg = randomBytes(static_cast<size_t>(i * 37));
        CHECK(cm.seal(msg.data(), msg.size(), wire));
        CHECK(ca.open(wire.data(), wire.size(), out) && out == msg);
        CHECK(ca.seal(msg.data(), msg.size(), wire));
        CHECK(cm.open(wire.data(), wire.size(), out) && out == msg);
    }

    // Replay: o'sha paketni qayta yuborish
    const Bytes msg = toBytes("lock");
    CHECK(cm.seal(msg.data(), msg.size(), wire));
    CHECK(ca.open(wire.data(), wire.size(), out));
    CHECK(!ca.open(wire.data(), wire.size(), out));

    // Buzilgandan keyin kanal yopiq qoladi
    Bytes wire2;
    CHECK(cm.seal(msg.data(), msg.size(), wire2));
    CHECK(!ca.open(wire2.data(), wire2.size(), out));

    // Aks yo'nalishdagi kalit bilan ochib bo'lmaydi
    SecureChannel cm2(m.txKey(), m.rxKey());
    CHECK(cm2.seal(msg.data(), msg.size(), wire));
    SecureChannel wrong(m.txKey(), m.rxKey()); // o'z tx'si bilan o'z paketini ochishga urinish
    CHECK(!wrong.open(wire.data(), wire.size(), out));
}

int main()
{
    testCrypto();
    testClassKey();
    testHandshake();
    testSecureChannel();
    std::printf("\nNatija: %d ta o'tdi, %d ta xato\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
