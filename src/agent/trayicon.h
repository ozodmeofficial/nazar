// O'quvchi uchun tizim tepsisidagi (tray) belgi: qo'l ko'tarish va ustozga yozish.
#pragma once

#include <QAction>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>

namespace nazar {

class AgentTray : public QObject {
    Q_OBJECT
public:
    explicit AgentTray(QObject* parent = nullptr);

    void setHandRaised(bool raised);
    void setTeacherCount(int count);
    void notify(const QString& title, const QString& text);

    static QIcon makeIcon(const QColor& color, const QString& badge = QString());

signals:
    void handRaiseToggled(bool raised);
    void chatRequested();

private:
    void refresh();

    QSystemTrayIcon m_tray;
    QMenu           m_menu;
    QAction*        m_handAction = nullptr;
    QAction*        m_chatAction = nullptr;
    QAction*        m_statusAction = nullptr;
    bool            m_handRaised = false;
    int             m_teachers = 0;
};

} // namespace nazar
