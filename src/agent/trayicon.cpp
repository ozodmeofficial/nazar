#include "agent/trayicon.h"

#include <QPainter>
#include <QPixmap>

namespace nazar {

QIcon AgentTray::makeIcon(const QColor& color, const QString& badge)
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(color);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(2, 2, 60, 60), 14, 14);
    // "ko'z" belgisi
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(10, 20, 44, 24));
    p.setBrush(color.darker(160));
    p.drawEllipse(QRectF(24, 22, 16, 20));
    if (!badge.isEmpty()) {
        p.setBrush(QColor(249, 115, 22));
        p.drawEllipse(QRectF(36, 36, 28, 28));
        p.setPen(Qt::white);
        QFont f = p.font();
        f.setPixelSize(18);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(36, 36, 28, 28), Qt::AlignCenter, badge);
    }
    return QIcon(pm);
}

AgentTray::AgentTray(QObject* parent) : QObject(parent)
{
    m_handAction = m_menu.addAction(tr("✋ Qo'l ko'tarish"));
    m_handAction->setCheckable(true);
    connect(m_handAction, &QAction::toggled, this, [this](bool on) {
        if (on == m_handRaised)
            return;
        m_handRaised = on;
        refresh();
        emit handRaiseToggled(on);
    });

    m_chatAction = m_menu.addAction(tr("✉ Ustozga yozish..."));
    connect(m_chatAction, &QAction::triggered, this, &AgentTray::chatRequested);

    m_menu.addSeparator();
    m_statusAction = m_menu.addAction(QString());
    m_statusAction->setEnabled(false);

    m_tray.setContextMenu(&m_menu);
    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            m_handAction->toggle();
    });
    refresh();
    m_tray.show();
}

void AgentTray::setHandRaised(bool raised)
{
    if (raised == m_handRaised)
        return;
    m_handRaised = raised;
    m_handAction->blockSignals(true);
    m_handAction->setChecked(raised);
    m_handAction->blockSignals(false);
    refresh();
}

void AgentTray::setTeacherCount(int count)
{
    m_teachers = count;
    refresh();
}

void AgentTray::notify(const QString& title, const QString& text)
{
    m_tray.showMessage(title, text, QSystemTrayIcon::Information, 5000);
}

void AgentTray::refresh()
{
    const QColor color = m_teachers > 0 ? QColor(37, 99, 235) : QColor(100, 116, 139);
    m_tray.setIcon(makeIcon(color, m_handRaised ? QStringLiteral("✋") : QString()));
    const QString status = m_teachers > 0 ? tr("Ustoz ulangan (%1)").arg(m_teachers)
                                          : tr("Ustoz kutilmoqda...");
    m_statusAction->setText(status);
    m_tray.setToolTip(QStringLiteral("Nazar — %1").arg(status));
    m_chatAction->setEnabled(m_teachers > 0);
}

} // namespace nazar
