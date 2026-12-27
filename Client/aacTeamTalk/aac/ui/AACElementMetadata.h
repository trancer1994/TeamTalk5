#pragma once

#include <QString>

class AACElementMetadata
{
public:
    QString label;             // The control's name. Spoken when focused
    QString speechText;        // How to say the name
    QString helpText;          // Spoken on hover and in help mode
    QString semanticTag;       // For semantic highlighting
    QString role;              // AAC role (button, label, status, etc.)
    QString description;       // Longer AAC description
    int urgency = 0;           // 0 = normal, higher = more urgent
    bool suppressInFatigue = false;
};
