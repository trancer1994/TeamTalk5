#pragma once

#include <QString>
#include <QWidget>

#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACElementMetadata.h"

namespace AAC {

inline AACAccessibilityManager* manager()
{
    return AACAccessibilityManager::instance();
}

inline void setElementHelp(QWidget* w, const QString& help)
{
    auto* reg = manager()->registry();
    AACElementMetadata md = reg->metadata(w);
    md.helpText = help;
    reg->setMetadata(w, md);
}

inline void setSemanticTag(QWidget* w, const QString& tag)
{
    auto* reg = manager()->registry();
    AACElementMetadata md = reg->metadata(w);
    md.semanticTag = tag;
    reg->setMetadata(w, md);
}

inline void setRole(QWidget* w, const QString& role)
{
    auto* reg = manager()->registry();
    AACElementMetadata md = reg->metadata(w);
    md.role = role;
    reg->setMetadata(w, md);
}

inline void setDescription(QWidget* w, const QString& desc)
{
    auto* reg = manager()->registry();
    AACElementMetadata md = reg->metadata(w);
    md.description = desc;
    reg->setMetadata(w, md);
}

inline void suppressInFatigue(QWidget* w, bool on = true)
{
    auto* reg = manager()->registry();
    AACElementMetadata md = reg->metadata(w);
    md.suppressInFatigue = on;
    reg->setMetadata(w, md);
}

} // namespace AAC
