// Nazar — IP manzilsiz avtomatik topish (lokal tarmoq, UDP broadcast).
//
//   Probe    (ustoz -> broadcast:47801) : "NZRD" | 0x01 | classId(8)
//   Announce (agent -> broadcast:47802 yoki javob sifatida unicast)
//                                       : "NZRD" | 0x02 | classId(8) | CBOR{...}
//
// classId sinf kalitidan hosil qilinadi, shuning uchun har bir ustoz faqat o'z
// sinfidagi kompyuterlarni ko'radi. Haqiqiy autentifikatsiya baribir TCP handshake'da.
#pragma once

#include <QByteArray>
#include <QHostAddress>
#include <QMetaType>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUdpSocket>
#include <QVariantMap>

#include <functional>

namespace nazar {

struct Announcement {
    QString      id;
    QString      host;
    QString      user;
    QString      os;
    QString      version;
    QStringList  macs;
    quint16      port = 0;
    QHostAddress address;
};

class DiscoveryResponder : public QObject {
    Q_OBJECT
public:
    using InfoProvider = std::function<QVariantMap()>;

    DiscoveryResponder(const QByteArray& classId, InfoProvider provider, QObject* parent = nullptr);
    bool start();
    void announceNow();

private:
    void onReadyRead();
    QByteArray buildAnnouncement() const;

    QByteArray   m_classId;
    InfoProvider m_provider;
    QUdpSocket   m_socket;
    QUdpSocket   m_sender;
    QTimer       m_timer;
};

class DiscoveryScanner : public QObject {
    Q_OBJECT
public:
    explicit DiscoveryScanner(const QByteArray& classId, QObject* parent = nullptr);
    bool start();
    void probe();

signals:
    void announced(const nazar::Announcement& announcement);

private:
    void onReadyRead();

    QByteArray m_classId;
    QUdpSocket m_socket;
    QTimer     m_timer;
};

} // namespace nazar

Q_DECLARE_METATYPE(nazar::Announcement)
