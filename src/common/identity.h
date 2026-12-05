// Ed25519 identifikatsiya kalitlarini saqlash/yuklash.
#pragma once

#include "core/crypto.h"

#include <QByteArray>
#include <QSettings>
#include <QString>

namespace nazar::identity {

// QSettings ichidagi `key` ostidan seed'ni yuklaydi; bo'lmasa yangisini yaratib saqlaydi.
core::KeyPair loadOrCreate(QSettings& settings, const QString& key);

bool fromSeed(const QByteArray& seed, core::KeyPair& out);

// Ochiq kalitdan qisqa, barqaror identifikator (16 hex belgi).
QString idFromPublicKey(const QByteArray& pub);

} // namespace nazar::identity
