// Ustoz paneli — asosiy oyna.
#pragma once

#include "core/crypto.h"

#include <QMainWindow>
#include <QSettings>

class QAction;
class QLabel;
class QLineEdit;
class QListView;
class QListWidget;
class QProgressBar;
class QSlider;

namespace nazar {

class Computer;
class ComputerDelegate;
class ComputerManager;
class ComputerModel;
class DemoBroadcaster;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    bool initialize();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    void buildToolbar();
    void buildChatDock();

    QList<Computer*> selectedComputers() const;
    QList<Computer*> targets(bool onlineOnly = true) const;
    bool             ensureTargets(const QList<Computer*>& list);

    void log(const QString& text);
    void updateStatus();
    void showContextMenu(const QPoint& pos);
    void openRemote(Computer* c, bool control);

    // Amallar
    void lockScreens(bool lock);
    void startDemo(bool fullscreen);
    void stopDemo();
    void sendMessage();
    void openWebsite();
    void runProgram();
    void sendFiles();
    void wakeComputers();
    void powerAction(const QString& action, const QString& title);
    void saveScreenshots();
    void showClassKey(bool firstRun = false);
    void removeSelected();
    void sendChat();

    QSettings         m_settings;
    core::KeyPair     m_teacher;
    QString           m_classKey;

    ComputerManager*  m_manager = nullptr;
    ComputerModel*    m_model = nullptr;
    ComputerDelegate* m_delegate = nullptr;
    DemoBroadcaster*  m_demo = nullptr;

    QListView*    m_view = nullptr;
    QListWidget*  m_log = nullptr;
    QLineEdit*    m_chatInput = nullptr;
    QLabel*       m_statusLabel = nullptr;
    QProgressBar* m_progress = nullptr;
    QSlider*      m_zoom = nullptr;
    QAction*      m_demoFullAction = nullptr;
    QAction*      m_demoWindowAction = nullptr;
    QAction*      m_demoStopAction = nullptr;
};

} // namespace nazar
