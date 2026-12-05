#include "master/computer.h"

namespace nazar {

Computer::Computer(const QString& computerId, QObject* parent) : QObject(parent), id(computerId) {}

} // namespace nazar
