#pragma once
#include "AACScreenBase.h"

class AACTextField;
class AACKeyButton;

class ChannelPasswordScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit ChannelPasswordScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;
    bool goBack() override;

    // Call this before showing the screen
    void setChannel(const QString& id);

signals:
    void passwordEntered(const QString& id, const QString& pw);
    void backRequested();

private:
    QString m_channelId;
    AACTextField* m_edit = nullptr;
    AACKeyButton* m_joinBtn = nullptr;
    AACKeyButton* m_cancelBtn = nullptr;
};
