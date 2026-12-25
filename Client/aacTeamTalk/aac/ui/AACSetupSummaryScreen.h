#pragma once
class AACToggle;
#include "AACScreenBase.h"
#include "core/AACSetupConfig.h"

class AACSetupSummaryScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSetupSummaryScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    void setConfig(const AACSetupConfig& cfg);

signals:
    void setupComplete(const AACSetupConfig& cfg);

private:
    AACSetupConfig m_cfg;
AACToggle* m_helpModeToggle = nullptr;
};
