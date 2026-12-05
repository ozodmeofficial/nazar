// Demo rejimi: ustoz ekranini BIR MARTA kodlab, barcha o'quvchilarga yuborish.
// Har bir qabul qiluvchi uchun alohida "kredit" (flow control): sekin kompyuter
// boshqalarni sekinlashtirmaydi — u kadrlarni o'tkazib yuborib, keyin to'liq kadr oladi.
#pragma once

#include "common/framecodec.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <memory>

namespace nazar {

class Computer;
class ComputerManager;

class DemoBroadcaster : public QObject {
    Q_OBJECT
public:
    explicit DemoBroadcaster(ComputerManager* manager, QObject* parent = nullptr);
    ~DemoBroadcaster() override;

    bool isActive() const { return m_active; }
    void start(const QList<Computer*>& targets, bool fullscreen);
    void stop();

signals:
    void activeChanged(bool active);

private:
    struct Peer {
        QPointer<Computer> computer;
        int                inFlight = 0;
        bool               needKey = true;
        QElapsedTimer      lastAck;
    };
    struct Encoded {
        EncodedFrame delta;
        EncodedFrame key;
    };

    void tick();
    void deliver(const Encoded& encoded);
    void onAck(Computer* c, bool needKey);

    ComputerManager*             m_manager;
    QList<Peer>                  m_peers;
    QTimer                       m_timer;
    std::shared_ptr<TileEncoder> m_encoder;
    bool                         m_active = false;
    bool                         m_encoding = false;
};

} // namespace nazar
