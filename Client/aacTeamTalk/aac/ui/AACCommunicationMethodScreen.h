#pragma once
#include "AACScreenBase.h"
#include "core/AACSetupConfig.h"

class AACKeyButton;

class AACCommunicationMethodScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACCommunicationMethodScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

signals:
    void communicationMethodChosen(CommMethod method);

private:
    static constexpr int GazeMs = 3000;
    AACKeyButton* m_gazeKey = nullptr;
};
