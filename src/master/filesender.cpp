#include "master/filesender.h"

#include "common/protocol.h"
#include "master/computer.h"
#include "master/computermanager.h"

#include <QFileInfo>
#include <QRandomGenerator>
#include <QtEndian>

namespace nazar {

namespace {
constexpr qint64 kChunkSize      = 256 * 1024;
constexpr qint64 kMaxPendingSend = 2 * 1024 * 1024;
} // namespace

FileSender::FileSender(ComputerManager* manager, const QString& path, const QList<Computer*>& targets,
                       QObject* parent)
    : QObject(parent), m_manager(manager), m_path(path)
{
    for (Computer* c : targets) {
        if (!c->isOnline())
            continue;
        auto t = std::make_unique<Target>();
        t->computer = c;
        t->id = QRandomGenerator::global()->generate();
        m_targets.push_back(std::move(t));
    }
    m_timer.setInterval(5);
    connect(&m_timer, &QTimer::timeout, this, &FileSender::pump);
    connect(manager, &ComputerManager::fileResult, this, &FileSender::onResult);
}

FileSender::~FileSender() = default;

QString FileSender::fileName() const
{
    return QFileInfo(m_path).fileName();
}

bool FileSender::start()
{
    const QFileInfo info(m_path);
    if (!info.isFile() || !info.isReadable() || m_targets.empty())
        return false;
    m_size = info.size();
    for (auto& t : m_targets) {
        t->file = std::make_unique<QFile>(m_path);
        if (!t->file->open(QIODevice::ReadOnly)) {
            t->done = true;
            continue;
        }
        if (!m_manager->sendMap(t->computer, Msg::FileBegin,
                                {{QStringLiteral("id"), t->id},
                                 {QStringLiteral("name"), info.fileName()},
                                 {QStringLiteral("size"), m_size}}))
            t->done = true;
    }
    m_timer.start();
    checkFinished();
    return true;
}

void FileSender::pump()
{
    qint64 totalSent = 0;
    for (auto& t : m_targets) {
        if (t->done) {
            totalSent += m_size;
            continue;
        }
        if (!t->computer || !t->computer->isOnline()) {
            t->done = true;
            t->ok = false;
            totalSent += m_size;
            continue;
        }
        if (!t->eofSent) {
            PeerConnection* conn = t->computer->conn;
            int budget = 8;
            while (budget-- > 0 && conn && conn->pendingBytes() < kMaxPendingSend && !t->file->atEnd()) {
                QByteArray chunk(4, Qt::Uninitialized);
                qToBigEndian<quint32>(t->id, chunk.data());
                const QByteArray data = t->file->read(kChunkSize);
                if (data.isEmpty())
                    break;
                chunk.append(data);
                if (!m_manager->send(t->computer, Msg::FileChunk, chunk)) {
                    t->done = true;
                    break;
                }
                t->sent += data.size();
            }
            if (!t->done && t->file->atEnd()) {
                m_manager->sendMap(t->computer, Msg::FileEnd, {{QStringLiteral("id"), t->id}});
                t->eofSent = true;
                t->file->close();
            }
        }
        totalSent += t->sent;
    }
    if (m_size > 0 && !m_targets.empty()) {
        const int percent = static_cast<int>(100 * totalSent / (m_size * static_cast<qint64>(m_targets.size())));
        if (percent != m_lastPercent) {
            m_lastPercent = percent;
            emit progress(qBound(0, percent, 100));
        }
    }
    checkFinished();
}

void FileSender::onResult(Computer* c, const QVariantMap& result)
{
    const quint32 id = result.value(QStringLiteral("id")).toUInt();
    for (auto& t : m_targets) {
        if (t->computer == c && t->id == id) {
            t->done = true;
            t->ok = result.value(QStringLiteral("ok")).toBool();
            break;
        }
    }
    checkFinished();
}

void FileSender::checkFinished()
{
    if (m_finished)
        return;
    int ok = 0, failed = 0;
    for (const auto& t : m_targets) {
        if (!t->done)
            return;
        if (t->ok)
            ++ok;
        else
            ++failed;
    }
    m_finished = true;
    m_timer.stop();
    emit progress(100);
    emit finished(ok, failed);
}

} // namespace nazar
