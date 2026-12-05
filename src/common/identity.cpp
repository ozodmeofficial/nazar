#include "common/identity.h"

#include "common/bytesconv.h"

namespace nazar::identity {

bool fromSeed(const QByteArray& seed, core::KeyPair& out)
{
    core::KeyPair kp;
    kp.secret = fromQ(seed);
    if (kp.secret.size() != 32 || !core::ed25519PublicFromSeed(kp.secret, kp.pub))
        return false;
    out = kp;
    return true;
}

core::KeyPair loadOrCreate(QSettings& settings, const QString& key)
{
    const QByteArray stored = QByteArray::fromBase64(settings.value(key).toByteArray());
    core::KeyPair kp;
    if (fromSeed(stored, kp))
        return kp;
    kp = core::ed25519Generate();
    settings.setValue(key, toQ(kp.secret).toBase64());
    settings.sync();
    return kp;
}

QString idFromPublicKey(const QByteArray& pub)
{
    const core::Bytes h = core::sha256(fromQ(pub));
    return QString::fromLatin1(toQ(core::slice(h, 0, 8)).toHex());
}

} // namespace nazar::identity
