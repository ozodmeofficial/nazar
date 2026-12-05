// O'quvchi kompyuterida ustoz ekranini ko'rsatish (demo rejimi).
#pragma once

#include <QImage>
#include <QWidget>

namespace nazar {

class DemoViewer : public QWidget {
    Q_OBJECT
public:
    explicit DemoViewer(QWidget* parent = nullptr);

    void start(bool fullscreen);
    void stop();
    void setFrame(const QImage& frame);
    bool isActive() const { return m_active; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QImage m_frame;
    bool   m_active = false;
    bool   m_fullscreen = false;
};

} // namespace nazar
