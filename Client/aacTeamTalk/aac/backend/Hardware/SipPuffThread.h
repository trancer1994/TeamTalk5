#pragma once
#include "AACInputController.h"

class SipPuffManager;
#include <QThread>

enum class SipPuffEvent { Sip, Puff, SipHold, PuffHold };

class SipPuffThread : public QThread
{
    Q_OBJECT
public:
    explicit SipPuffThread(AACInputController* controller,
                           SipPuffManager* manager);

protected:
    void run() override;

private:
    SipPuffEvent readSipPuffEvent();
    AACInputController* controller;
    SipPuffManager*     m_manager;
    bool running = true;
};
