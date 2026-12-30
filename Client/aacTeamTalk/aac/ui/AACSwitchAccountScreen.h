#pragma once

#include "AACScreenBase.h"
#include "models/serverinfo.h"

// The person's other saved logins for the server they are on. Choosing one switches straight
// away, because they are on that server already and the login is their own. Back changes nothing.
class AACSwitchAccountScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACSwitchAccountScreen(const ServerInfo& now, const QList<ServerInfo>& others,
                           AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { return close(); }
    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }
    QString shortHelp() const override;

signals:
    void loginChosen(const ServerInfo& login);
    void anotherLoginRequested();

protected:
    void showEvent(QShowEvent* event) override;

private:
    QString m_using;
    bool m_opened = false;
};
