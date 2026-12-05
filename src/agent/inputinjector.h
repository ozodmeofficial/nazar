// O'quvchi kompyuterida klaviatura va sichqoncha hodisalarini yaratish.
// Platformaga xos qismlar: inputinjector_win.cpp (SendInput),
// inputinjector_x11.cpp (XTest), inputinjector_null.cpp (qo'llab-quvvatlanmaydi).
#pragma once

#include <QPoint>
#include <QRect>
#include <QString>

#include <memory>

namespace nazar {

class InputInjector {
public:
    InputInjector();
    ~InputInjector();

    bool isSupported() const;

    // Koordinatalar fizik piksellarda (virtual ish stoli bo'yicha).
    void mouseMove(const QPoint& pos);
    void mouseButton(int button, bool down); // 1 — chap, 2 — o'ng, 4 — o'rta
    void wheel(int delta);                   // 120 = bitta "tishcha"
    void key(int qtKey, const QString& text, bool down);
    void releaseAll();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace nazar
