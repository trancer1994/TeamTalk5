#pragma once
#include "AACScreenBase.h"

class AACTextField;
class AACKeyButton;

class NicknameScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit NicknameScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;
    bool goBack() override { emit cancelled(); return true; }

signals:
    void nicknameChosen(const QString& name);
    void cancelled();

private:
    AACTextField* m_edit = nullptr;
    AACKeyButton* m_okBtn = nullptr;
    AACKeyButton* m_cancelBtn = nullptr;
};
