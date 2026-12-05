#include "common/protocol.h"

#include <QCborMap>
#include <QCborValue>

namespace nazar {

QByteArray encodeMap(const QVariantMap& map)
{
    return QCborMap::fromVariantMap(map).toCborValue().toCbor();
}

QVariantMap decodeMap(const QByteArray& data)
{
    const QCborValue value = QCborValue::fromCbor(data);
    if (!value.isMap())
        return {};
    return value.toMap().toVariantMap();
}

} // namespace nazar
