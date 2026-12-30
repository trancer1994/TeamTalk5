#pragma once

#include <QObject>
#include <QAccessible>
#include <QHash>
#include <QWidget>

#include "AACElementMetadata.h"

class AACElementRegistry : public QObject
{
    Q_OBJECT
public:
    explicit AACElementRegistry(QObject* parent = nullptr)
        : QObject(parent)
    {}

    void setMetadata(QWidget* w, const AACElementMetadata& md)
    {
        // A new control must never get the words of one that has gone
        if (!m_map.contains(w))
            connect(w, &QObject::destroyed, this, [this, w]() { m_map.remove(w); });
        m_map[w] = md;
        emit metadataChanged(w);
    }

    AACElementMetadata metadata(QWidget* w) const
    {
        return m_map.value(w);
    }

    // What to call a control aloud. One without a label is called what a screen reader calls it,
    // so its name is always the one it has now. Keys that write say nothing (setWrites).
    QString nameOf(QWidget* w) const
    {
        const QString label = metadata(w).label;
        if (!label.isEmpty() || !w || w->property("aacWrites").toBool())
            return label;
        const QAccessibleInterface* control = QAccessible::queryAccessibleInterface(w);
        return control ? control->text(QAccessible::Name) : QString();
    }

    // Letters are heard as they are typed, so a key that also said its name would say them twice
    static void setWrites(QWidget* key, bool writes = true) { key->setProperty("aacWrites", writes); }

signals:
    void metadataChanged(QWidget* w);

private:
    QHash<QWidget*, AACElementMetadata> m_map;
};
