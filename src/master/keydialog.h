// Sinf kalitini ko'rsatish va ustoz identifikatsiyasini eksport/import qilish.
#pragma once

#include <QDialog>

namespace nazar {

class KeyDialog : public QDialog {
    Q_OBJECT
public:
    KeyDialog(const QString& classKey, const QByteArray& teacherSeed, bool firstRun, QWidget* parent = nullptr);

    // Import qilingan seed (agar foydalanuvchi import qilgan bo'lsa).
    QByteArray importedSeed() const { return m_importedSeed; }

private:
    void exportIdentity();
    void importIdentity();

    QString    m_classKey;
    QByteArray m_seed;
    QByteArray m_importedSeed;
};

} // namespace nazar
