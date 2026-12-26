#pragma once

#include <QObject>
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

signals:
    void metadataChanged(QWidget* w);

private:
    QHash<QWidget*, AACElementMetadata> m_map;
};
