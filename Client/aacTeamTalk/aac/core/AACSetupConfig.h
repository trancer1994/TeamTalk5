#pragma once

#include <QString>

enum class CommMethod { TouchClick, GazeDwell, SwitchScanning };

// How somebody uses their switch. Only the first, second and fourth can be chosen. Step scanning
// with one switch waits until holding it can choose. One switch already takes a sip or a puff.
enum class SwitchActivationMethod { AutoScan, DualSwitch, StepScan, SipAndPuff, SipOnly, PuffOnly };

enum class TypingMethod { KeyboardOnly, SymbolGrid, Both };

// The symbol grid is hidden until the app can get its pictures from a symbol library. Everything
// that leads to it asks here, so changing this to true brings all of it back.
inline bool symbolGridShown() { return false; }

// Language in App Settings is hidden until the app has translations
inline bool languageShown() { return false; }

// Step scanning speed is hidden until holding a switch repeats
inline bool stepRepeatShown() { return false; }

// What somebody chose in the setup screens.
// AACProfile is something else: a ready-made vocabulary and grid.
struct AACSetupConfig {
    CommMethod commMethod = CommMethod::TouchClick;
    SwitchActivationMethod switchMethod = SwitchActivationMethod::AutoScan; // with SwitchScanning
    TypingMethod typingMethod = TypingMethod::KeyboardOnly;
    QString vocabId = QStringLiteral("core");
    bool helpMode = false;
};
