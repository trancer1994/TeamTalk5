#pragma once
#include "AACInputController.h"

class SipPuffManager;
#include <QObject>
#include <QTimer>

class SipPuffQtDevice : public QObject
{
    Q_OBJECT
public:
    explicit SipPuffQtDevice(AACInputController* controller,
                             SipPuffManager* manager);

    // A game controller, or an adaptive controller with a switch plugged in.
    // Its A button is a sip.
    static bool controllerConnected();
    void watchController();

signals:
    void sip();
    void puff();
    void sipHold();
    void puffHold();

private slots:
    void onSip();
    void onPuff();
    void onSipHold();
    void onPuffHold();

private:
    void readController();
    QTimer m_controllerTimer;
    int    m_controllerSlot = -1;
    bool   m_buttonDown = false;

    AACInputController* controller;
    SipPuffManager*     m_manager;
};
