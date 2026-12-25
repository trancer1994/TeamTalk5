#pragma once

#include <QString>

enum class CommMethod { TouchClick, GazeDwell, SwitchScanning };

enum class TypingMethod { KeyboardOnly, SymbolGrid, Both };

// What somebody chose in the setup screens.
// AACProfile is something else: a ready-made vocabulary and grid.
struct AACSetupConfig {
    CommMethod commMethod = CommMethod::TouchClick;
    TypingMethod typingMethod = TypingMethod::KeyboardOnly;
    QString vocabId = QStringLiteral("core");
    bool helpMode = false;
};
