#pragma once

#include "AACScreenBase.h"
#include "models/serverinfo.h"

class AACKeyButton;
class AACToggle;
class QLabel;

// Copies a tt:// link to a server, for somebody else to open. Their login is only in it if they
// ask for that each time, and a channel password never is. The link itself is not shown, because
// it can have a password in it.
class AACShareServerScreen : public AACScreenBase
{
    Q_OBJECT
public:
    // The server can name a channel. channelName is what people call it.
    AACShareServerScreen(const ServerInfo& server, const QString& channelName, bool channelNeedsPassword,
                         AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { return close(); }
    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }
    QString shortHelp() const override;

protected:
    void showEvent(QShowEvent* event) override;

private:
    void onLoginChanged(bool included);
    void copy();
    void showStatus(const QString& text);
    void say(const QString& text);

    const ServerInfo m_server;
    QStringList m_about; // what it leads to, and why it may not be enough
    bool m_copied = false;
    bool m_opened = false;

    AACToggle* m_login = nullptr; // only if there is one
    QLabel* m_status = nullptr;
};
