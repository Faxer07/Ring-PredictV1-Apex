// For the tests of cards and pages: says what is cut short, sticks out, or lies on something else at the size a widget
// has at the moment. Nothing to complain about gives an empty text.
#pragma once

#include <QAbstractButton>
#include <QAbstractSlider>
#include <QComboBox>
#include <QLabel>
#include <QLayout>
#include <QScrollArea>
#include <QWidget>

namespace crowded {

// A page by itself that takes the size it is given, as it does in the app's window. An ordinary window would not always on
// Windows: it gets no more than the screen has, and no less height than its texts would like.
template <typename Page> struct AnySize : Page {
    template <typename... Args> explicit AnySize(Args&&... args) : Page(std::forward<Args>(args)...) {
        this->setWindowFlag(Qt::FramelessWindowHint);
        this->setMinimumSize(1, 1);
    }
    bool hasHeightForWidth() const override { return false; }
};

inline QString nameOf(const QWidget* w) {
    QString text = w->accessibleName();
    if (const auto* label = qobject_cast<const QLabel*>(w)) text = label->text();
    if (const auto* button = qobject_cast<const QAbstractButton*>(w)) text = button->text();
    return QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(w->metaObject()->className()), text.left(40));
}

// The visible widgets with nothing in a layout inside them. What lies on a widget that paints itself, such as the
// buttons on the map, is meant to lie there; what is in a scrolling area is looked at by itself.
inline void collect(QWidget* w, QList<QWidget*>& out) {
    bool holds = false;
    if (w->layout() && !qobject_cast<QScrollArea*>(w)) for (QObject* child : w->children()) {
        QWidget* inside = qobject_cast<QWidget*>(child);
        if (!inside || inside->isWindow() || !inside->isVisibleTo(w)) continue;
        holds = true;
        collect(inside, out);
    }
    if (!holds && w->metaObject() != &QWidget::staticMetaObject) out << w;
}

inline QString trouble(QWidget* root) {
    QList<QWidget*> parts;
    collect(root, parts);
    QList<QRect> places;
    for (QWidget* w : parts) {
        if (const QScrollArea* area = qobject_cast<QScrollArea*>(w)) {
            if (area->widget()->width() > area->viewport()->width()) return nameOf(area->widget()) + QStringLiteral(" is wider than the area it scrolls in");
            if (const QString inside = trouble(area->widget()); !inside.isEmpty()) return inside;
        }
        const QRect at(w->mapTo(root, QPoint()), w->size());
        if (!root->rect().contains(at)) return nameOf(w) + QStringLiteral(" sticks out");
        const QLabel* label = qobject_cast<QLabel*>(w);
        const bool wraps = label && label->wordWrap();
        const QSize least = w->minimumSizeHint();
        if (w->width() < (label && !wraps ? w->sizeHint().width() : least.width())) return nameOf(w) + QStringLiteral(" is too narrow");
        if (w->height() < (w->hasHeightForWidth() ? w->heightForWidth(w->width()) : least.height())) return nameOf(w) + QStringLiteral(" is too low");
        for (int i = 0; i < places.size(); i++) if (at.intersects(places[i])) return nameOf(w) + QStringLiteral(" lies on ") + nameOf(parts[i]);
        places << at;
    }
    return parts.isEmpty() ? QStringLiteral("there is nothing in it") : QString();
}

} // namespace crowded
