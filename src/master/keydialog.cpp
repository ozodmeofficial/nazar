#include "master/keydialog.h"

#include "common/identity.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace nazar {

KeyDialog::KeyDialog(const QString& classKey, const QByteArray& teacherSeed, bool firstRun, QWidget* parent)
    : QDialog(parent), m_classKey(classKey), m_seed(teacherSeed)
{
    setWindowTitle(tr("Sinf kaliti — Nazar"));
    setMinimumWidth(620);

    auto* layout = new QVBoxLayout(this);

    if (firstRun) {
        auto* welcome = new QLabel(tr("<h2>Xush kelibsiz! 👋</h2>"
                                      "<p>Nazar o'rnatildi. Quyidagi <b>sinf kaliti</b>ni o'quvchilar kompyuteridagi "
                                      "agentga bir marta kiriting — boshqa hech narsa kerak emas: IP manzil ham, "
                                      "MAC manzil ham kiritilmaydi. Kompyuterlar o'zi topiladi.</p>"),
                                   this);
        welcome->setWordWrap(true);
        layout->addWidget(welcome);
    } else {
        auto* info = new QLabel(tr("O'quvchilar kompyuteridagi agentga shu kalitni kiriting:"), this);
        layout->addWidget(info);
    }

    auto* keyLabel = new QLabel(classKey, this);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(20);
    mono.setBold(true);
    keyLabel->setFont(mono);
    keyLabel->setAlignment(Qt::AlignCenter);
    keyLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    keyLabel->setStyleSheet(QStringLiteral(
        "QLabel { background: #0f172a; color: #e2e8f0; border-radius: 10px; padding: 18px; }"));
    layout->addWidget(keyLabel);

    auto* copyButton = new QPushButton(tr("📋 Nusxa olish"), this);
    connect(copyButton, &QPushButton::clicked, this, [this, copyButton] {
        QApplication::clipboard()->setText(m_classKey);
        copyButton->setText(tr("✅ Nusxa olindi"));
    });
    layout->addWidget(copyButton);

    auto* note = new QLabel(tr("<p style='color:gray'>Kalitda maxfiy ma'lumot yo'q — u faqat <i>qaysi ustozga</i> "
                               "ishonishni bildiradi. Ustozning maxfiy kaliti faqat shu kompyuterda saqlanadi. "
                               "Boshqa kompyuterdan ham shu sinfni boshqarish uchun uni eksport qilib, "
                               "o'sha yerda import qiling.</p>"),
                            this);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* row = new QHBoxLayout();
    auto* exportButton = new QPushButton(tr("⬆ Ustoz kalitini eksport qilish..."), this);
    auto* importButton = new QPushButton(tr("⬇ Import qilish..."), this);
    connect(exportButton, &QPushButton::clicked, this, &KeyDialog::exportIdentity);
    connect(importButton, &QPushButton::clicked, this, &KeyDialog::importIdentity);
    row->addWidget(exportButton);
    row->addWidget(importButton);
    layout->addLayout(row);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    layout->addWidget(buttons);
}

void KeyDialog::exportIdentity()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Ustoz kalitini saqlash"),
                                                      QStringLiteral("nazar-ustoz.nazarkey"),
                                                      tr("Nazar kaliti (*.nazarkey)"));
    if (path.isEmpty())
        return;
    QJsonObject obj;
    obj.insert(QStringLiteral("format"), QStringLiteral("nazar-teacher-key"));
    obj.insert(QStringLiteral("version"), 1);
    obj.insert(QStringLiteral("seed"), QString::fromLatin1(m_seed.toBase64()));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Xato"), f.errorString());
        return;
    }
    f.write(QJsonDocument(obj).toJson());
    QMessageBox::information(this, tr("Tayyor"),
                             tr("Saqlandi. Bu faylni maxfiy saqlang — u bilan istalgan kishi sinfingizni "
                                "boshqara oladi."));
}

void KeyDialog::importIdentity()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Ustoz kalitini ochish"), QString(),
                                                      tr("Nazar kaliti (*.nazarkey)"));
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Xato"), f.errorString());
        return;
    }
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    const QByteArray seed = QByteArray::fromBase64(obj.value(QStringLiteral("seed")).toString().toLatin1());
    core::KeyPair kp;
    if (obj.value(QStringLiteral("format")).toString() != QLatin1String("nazar-teacher-key")
        || !identity::fromSeed(seed, kp)) {
        QMessageBox::warning(this, tr("Xato"), tr("Fayl noto'g'ri yoki buzilgan."));
        return;
    }
    if (QMessageBox::question(this, tr("Tasdiqlash"),
                              tr("Joriy ustoz kaliti almashtiriladi. Eski kalit bilan ulangan o'quvchilar "
                                 "endi bu kompyuterni tanimaydi. Davom etilsinmi?"))
        != QMessageBox::Yes)
        return;
    m_importedSeed = seed;
    accept();
}

} // namespace nazar
