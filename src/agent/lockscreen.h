// Ekranni qulflash: har bir monitorga to'liq ekranli qora oyna + klaviatura/sichqonchani ushlash.
// Windows'da qo'shimcha ravishda past darajali hook'lar Alt+Tab, Win tugmasi va h.k.ni bloklaydi
// (Ctrl+Alt+Del tizim tomonidan himoyalangan — uni hech qaysi dastur bloklay olmaydi).
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>

namespace nazar {

class LockWindow : public QWidget {
    Q_OBJECT
public:
    explicit LockWindow(const QString& text, QWidget* parent = nullptr);
    void setText(const QString& text);
    void allowClose() { m_allowClose = true; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QString m_text;
    bool    m_allowClose = false;
};

class LockScreen : public QObject {
    Q_OBJECT
public:
    explicit LockScreen(QObject* parent = nullptr);
    ~LockScreen() override;

    void show(const QString& text);
    void hide();
    bool isActive() const { return !m_windows.isEmpty(); }

    // Windows: tizim darajasidagi klaviatura/sichqoncha hook'lari (demo rejimida ham ishlatiladi).
    static void setInputBlocked(bool blocked);

private:
    void keepOnTop();

    QList<QPointer<LockWindow>> m_windows;
    QTimer m_raiseTimer;
};

} // namespace nazar
