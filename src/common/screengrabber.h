// Ekranni olish (MVP: QScreen::grabWindow, GUI oqimida chaqirilishi shart).
// Keyingi bosqich: DXGI Desktop Duplication (Windows), PipeWire portal (Wayland),
// ScreenCaptureKit (macOS) — ular ancha tezroq va kursorni alohida beradi.
#pragma once

#include <QImage>
#include <QPoint>

namespace nazar {

struct CapturedScreen {
    QImage image;          // fizik piksellarda, Format_RGB32
    QPoint physicalOrigin; // virtual ish stolidagi joylashuvi (fizik piksel)
    bool   isValid() const { return !image.isNull(); }
};

CapturedScreen grabPrimaryScreen();

} // namespace nazar
