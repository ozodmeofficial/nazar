// Bitta faylni bir nechta kompyuterga parallel yuborish (tarmoq bo'g'ilmasligi uchun flow control bilan).
#pragma once

#include <QFile>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>

#include <memory>
#include <vector>

namespace nazar {

class Computer;
class ComputerManager;

class FileSender : public QObject {
    Q_OBJECT
public:
    FileSender(ComputerManager* manager, const QString& path, const QList<Computer*>& targets,
               QObject* parent = nullptr);
    ~FileSender() override;

    bool    start();
    QString fileName() const;

signals:
    void progress(int percent);
    void finished(int succeeded, int failed);

private:
    struct Target {
        QPointer<Computer>     computer;
        quint32                id = 0;
        std::unique_ptr<QFile> file;
        qint64                 sent = 0;
        bool                   eofSent = false;
        bool                   done = false;
        bool                   ok = false;
    };

    void pump();
    void onResult(Computer* c, const QVariantMap& result);
    void checkFinished();

    ComputerManager* m_manager;
    QString          m_path;
    qint64           m_size = 0;
    std::vector<std::unique_ptr<Target>> m_targets;
    QTimer           m_timer;
    int              m_lastPercent = -1;
    bool             m_finished = false;
};

} // namespace nazar
