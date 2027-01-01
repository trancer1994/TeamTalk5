#pragma once
#include "AACScreenBase.h"
#include "AACKeyButton.h"

class ConnectionHubScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit ConnectionHubScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override;

signals:
    void connectManualRequested();
    void findServersRequested();
    void publicServersRequested();
    void joinCodeRequested();
    void qrScanRequested();
    void reconnectRequested();
    void backRequested();

protected:
    QString contextualHelp() const override;
    QString keyboardHelp() const override;
    void showEvent(QShowEvent* event) override;

private:
    void showReconnect();

    AACKeyButton* m_reconnectBtn = nullptr;
};
