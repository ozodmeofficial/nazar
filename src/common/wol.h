// Wake-on-LAN. MAC manzillarni foydalanuvchi kiritmaydi — agent ularni o'zi
// yig'ib ustozga yuboradi, ustoz esa oflayn kompyuterlar uchun eslab qoladi.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace nazar::wol {

QByteArray magicPacket(const QString& mac); // noto'g'ri MAC bo'lsa — bo'sh
int        wake(const QStringList& macs);   // yuborilgan paketlar soni

} // namespace nazar::wol
