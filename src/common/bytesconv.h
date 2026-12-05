#pragma once

#include "core/crypto.h"

#include <QByteArray>

namespace nazar {

inline QByteArray toQ(const core::Bytes& b)
{
    return QByteArray(reinterpret_cast<const char*>(b.data()), static_cast<qsizetype>(b.size()));
}

inline core::Bytes fromQ(const QByteArray& a)
{
    const auto* p = reinterpret_cast<const uint8_t*>(a.constData());
    return core::Bytes(p, p + a.size());
}

} // namespace nazar
