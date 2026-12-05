// Masofadan ko'rish va boshqarish oynasi.
#pragma once

#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include <QWidget>

class QAction;

namespace nazar {

class Computer;
class ComputerManager;

class RemoteCanvas : public QWidget {
    Q_OBJECT
public:
    RemoteCanvas(ComputerManager* manager, Computer* computer, QWidget* parent = nullptr);
    void setControlEnabled(bool enabled);
    bool controlEnabled() const { return m_control; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    bool event(QEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    QRectF targetRect() const;
    bool   normalize(const QPointF& pos, double& nx, double& ny) const;
    void   sendInput(const QVariantMap& event);
    void   flushMove();

    ComputerManager*  m_manager;
    QPointer<Computer> m_computer;
    bool              m_control = false;
    QTimer            m_moveTimer;
    bool              m_pendingMove = false;
    double            m_moveX = 0;
    double            m_moveY = 0;
    QList<int>        m_pressedKeys;
};

class RemoteWindow : public QWidget {
    Q_OBJECT
public:
    RemoteWindow(ComputerManager* manager, Computer* computer, bool control, QWidget* parent = nullptr);
    ~RemoteWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void updateTitle();
    void saveScreenshot();

    ComputerManager*   m_manager;
    QPointer<Computer> m_computer;
    RemoteCanvas*      m_canvas;
    QAction*           m_controlAction;
};

} // namespace nazar
