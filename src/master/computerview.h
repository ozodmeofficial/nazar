// Kompyuterlar paneli: model + chizuvchi (delegate) — har bir kompyuter "plitka" ko'rinishida.
#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QStyledItemDelegate>

namespace nazar {

class Computer;
class ComputerManager;

class ComputerModel : public QAbstractListModel {
    Q_OBJECT
public:
    explicit ComputerModel(ComputerManager* manager, QObject* parent = nullptr);

    int      rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;

    Computer*   at(int row) const;
    QModelIndex indexOf(Computer* c) const;
    void        relayout();

private:
    void onAdded(Computer* c);
    void onRemoved(Computer* c);
    void onChanged(Computer* c);

    QList<Computer*> m_items;
};

class ComputerDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit ComputerDelegate(QObject* parent = nullptr);

    void setTileWidth(int width) { m_tileWidth = width; }
    int  tileWidth() const { return m_tileWidth; }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void  paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    int m_tileWidth = 280;
};

} // namespace nazar
