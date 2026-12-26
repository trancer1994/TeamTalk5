#pragma once

#include "AACScreenBase.h"

class AACKeyButton;

// Simple connecting screen:
// - “Connecting…” label
// - Cancel button
// - No settings buttons (per Option A1)
class ConnectingScreen : public AACScreenBase {
    Q_OBJECT
public:
    explicit ConnectingScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

signals:
    void cancelRequested();

private:
    AACKeyButton* m_cancelButton = nullptr;
};
