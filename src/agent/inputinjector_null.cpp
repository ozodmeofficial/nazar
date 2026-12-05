#include "agent/inputinjector.h"

namespace nazar {

struct InputInjector::Impl {};

InputInjector::InputInjector() : d(std::make_unique<Impl>()) {}
InputInjector::~InputInjector() = default;

bool InputInjector::isSupported() const { return false; }
void InputInjector::mouseMove(const QPoint&) {}
void InputInjector::mouseButton(int, bool) {}
void InputInjector::wheel(int) {}
void InputInjector::key(int, const QString&, bool) {}
void InputInjector::releaseAll() {}

} // namespace nazar
