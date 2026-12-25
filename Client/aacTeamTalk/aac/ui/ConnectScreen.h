#pragma once
#include "AACScreenBase.h"

struct ConnectDetails {
    QString host;
    quint16 port;
    QString username;
    QString password;
};

enum class ConnectMode {
    MetadataDriven,
    Manual
};

class AACTextField;
class AACKeyButton;
class QLabel;

class ConnectScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit ConnectScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    void setMode(ConnectMode mode);
    void setMetadata(const QString& host, quint16 port);
void showReconnectSpinner();
void hideReconnectSpinner();
    void setUiEnabled(bool enabled);
    // Shows what went wrong and says it. An empty message clears it.
    void setErrorMessage(const QString& message);

protected:
    void keyPressEvent(QKeyEvent* e) override;

signals:
    void cycleNextMode();
    void cyclePrevMode();
    void connectRequested(const ConnectDetails& info);
    void backRequested();
void reconnectRequested();
void reconnectCancelled();

private:
    void speak(const QString& text);
    ConnectMode m_mode = ConnectMode::Manual;

    AACTextField* m_hostEdit = nullptr;
    AACTextField* m_portEdit = nullptr;
    AACTextField* m_userEdit = nullptr;
    AACTextField* m_passEdit = nullptr;
    QLabel* m_errorLabel = nullptr;
QWidget* m_reconnectOverlay = nullptr;
QLabel*  m_reconnectLabel   = nullptr;

    AACKeyButton* m_connectBtn = nullptr;
    AACKeyButton* m_backBtn = nullptr;
    AACKeyButton* m_reconnectBtn = nullptr; // NEW
};
