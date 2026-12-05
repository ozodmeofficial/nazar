#include "master/computerview.h"

#include "master/computer.h"
#include "master/computermanager.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>

namespace nazar {

// ------------------------------------------------------------------ Model

ComputerModel::ComputerModel(ComputerManager* manager, QObject* parent) : QAbstractListModel(parent)
{
    connect(manager, &ComputerManager::computerAdded, this, &ComputerModel::onAdded);
    connect(manager, &ComputerManager::computerRemoved, this, &ComputerModel::onRemoved);
    connect(manager, &ComputerManager::computerChanged, this, &ComputerModel::onChanged);
    connect(manager, &ComputerManager::frameUpdated, this, &ComputerModel::onChanged);
    for (Computer* c : manager->computers())
        m_items.append(c);
}

int ComputerModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant ComputerModel::data(const QModelIndex& index, int role) const
{
    Computer* c = at(index.row());
    if (!c)
        return {};
    switch (role) {
    case Qt::DisplayRole:
        return c->displayName();
    case Qt::ToolTipRole:
        return tr("%1\nFoydalanuvchi: %2\nOS: %3\nIP: %4\nMAC: %5")
            .arg(c->displayName(), c->user, c->os, c->address.toString(), c->macs.join(QStringLiteral(", ")));
    default:
        return {};
    }
}

Computer* ComputerModel::at(int row) const
{
    return (row >= 0 && row < m_items.size()) ? m_items.at(row) : nullptr;
}

QModelIndex ComputerModel::indexOf(Computer* c) const
{
    const auto row = m_items.indexOf(c);
    return row < 0 ? QModelIndex() : index(static_cast<int>(row));
}

void ComputerModel::relayout()
{
    emit layoutAboutToBeChanged();
    emit layoutChanged();
}

void ComputerModel::onAdded(Computer* c)
{
    if (m_items.contains(c))
        return;
    // Nomi bo'yicha tartiblangan joyga qo'shamiz.
    int row = 0;
    while (row < m_items.size()
           && m_items.at(row)->displayName().compare(c->displayName(), Qt::CaseInsensitive) <= 0)
        ++row;
    beginInsertRows(QModelIndex(), row, row);
    m_items.insert(row, c);
    endInsertRows();
}

void ComputerModel::onRemoved(Computer* c)
{
    const auto row = m_items.indexOf(c);
    if (row < 0)
        return;
    beginRemoveRows(QModelIndex(), static_cast<int>(row), static_cast<int>(row));
    m_items.removeAt(row);
    endRemoveRows();
}

void ComputerModel::onChanged(Computer* c)
{
    const QModelIndex idx = indexOf(c);
    if (idx.isValid())
        emit dataChanged(idx, idx);
}

// ------------------------------------------------------------------ Delegate

ComputerDelegate::ComputerDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize ComputerDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const
{
    const int thumbH = (m_tileWidth - 16) * 9 / 16;
    return QSize(m_tileWidth, thumbH + 60);
}

void ComputerDelegate::paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const auto* model = qobject_cast<const ComputerModel*>(index.model());
    Computer* c = model ? model->at(index.row()) : nullptr;
    if (!c)
        return;

    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);

    const QPalette& pal = option.palette;
    const bool selected = option.state.testFlag(QStyle::State_Selected);
    const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
    const QRectF card = QRectF(option.rect).adjusted(4, 4, -4, -4);

    // Karta foni
    QColor bg = pal.color(QPalette::Base);
    if (selected)
        bg = pal.color(QPalette::Highlight).lighter(185);
    else if (hovered)
        bg = pal.color(QPalette::AlternateBase);
    QPainterPath path;
    path.addRoundedRect(card, 10, 10);
    p->fillPath(path, bg);

    QColor border = pal.color(QPalette::Mid);
    qreal borderWidth = 1.0;
    if (c->handRaised) {
        border = QColor(249, 115, 22);
        borderWidth = 3.0;
    } else if (selected) {
        border = pal.color(QPalette::Highlight);
        borderWidth = 2.0;
    }
    p->setPen(QPen(border, borderWidth));
    p->drawPath(path);

    // Ekran ko'rinishi
    const QRectF thumb(card.left() + 8, card.top() + 8, card.width() - 16, (card.width() - 16) * 9.0 / 16.0);
    QPainterPath thumbPath;
    thumbPath.addRoundedRect(thumb, 6, 6);
    p->fillPath(thumbPath, QColor(24, 28, 38));
    const bool online = c->isOnline();
    if (!c->frame.isNull()) {
        const QSizeF scaled = QSizeF(c->frame.size()).scaled(thumb.size(), Qt::KeepAspectRatio);
        const QRectF target(thumb.center().x() - scaled.width() / 2, thumb.center().y() - scaled.height() / 2,
                            scaled.width(), scaled.height());
        p->save();
        p->setClipPath(thumbPath);
        if (!online)
            p->setOpacity(0.3);
        p->drawImage(target, c->frame);
        p->restore();
    }
    if (!online) {
        p->setPen(QColor(203, 213, 225));
        QFont f = option.font;
        f.setBold(true);
        p->setFont(f);
        p->drawText(thumb, Qt::AlignCenter, c->isConnecting() ? tr("Ulanmoqda...") : tr("Oflayn"));
    }

    // Belgilar (badge) — rasm ustida
    QStringList badges;
    if (c->handRaised) badges << QStringLiteral("✋");
    if (c->locked)     badges << QStringLiteral("🔒");
    if (c->inDemo)     badges << QStringLiteral("📺");
    if (!badges.isEmpty()) {
        QFont bf = option.font;
        bf.setPointSizeF(bf.pointSizeF() * 1.3);
        p->setFont(bf);
        const QString text = badges.join(QLatin1Char(' '));
        const QFontMetricsF fm(bf);
        const QRectF badgeRect(thumb.right() - fm.horizontalAdvance(text) - 16, thumb.top() + 6,
                               fm.horizontalAdvance(text) + 10, fm.height() + 4);
        QPainterPath bp;
        bp.addRoundedRect(badgeRect, 6, 6);
        p->fillPath(bp, QColor(0, 0, 0, 150));
        p->setPen(Qt::white);
        p->drawText(badgeRect, Qt::AlignCenter, text);
    }

    // Nom va holat nuqtasi
    const qreal textTop = thumb.bottom() + 8;
    const QRectF dot(card.left() + 10, textTop + 5, 10, 10);
    p->setPen(Qt::NoPen);
    p->setBrush(online ? QColor(34, 197, 94) : QColor(148, 163, 184));
    p->drawEllipse(dot);

    QFont nameFont = option.font;
    nameFont.setBold(true);
    p->setFont(nameFont);
    p->setPen(pal.color(QPalette::Text));
    const QRectF nameRect(dot.right() + 6, textTop, card.right() - dot.right() - 14, QFontMetricsF(nameFont).height());
    p->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                QFontMetricsF(nameFont).elidedText(c->displayName(), Qt::ElideRight, nameRect.width()));

    QFont small = option.font;
    small.setPointSizeF(small.pointSizeF() * 0.9);
    p->setFont(small);
    p->setPen(pal.color(QPalette::PlaceholderText));
    const QRectF userRect(card.left() + 10, nameRect.bottom() + 2, card.width() - 20, QFontMetricsF(small).height());
    const QString userText = c->user.isEmpty() ? QStringLiteral("—") : c->user;
    p->drawText(userRect, Qt::AlignLeft | Qt::AlignVCenter,
                QFontMetricsF(small).elidedText(userText, Qt::ElideRight, userRect.width()));

    p->restore();
}

} // namespace nazar
