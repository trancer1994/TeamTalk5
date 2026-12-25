#pragma once
#include "AACInputController.h"

class SipPuffManager;
#include <QObject>

class SipPuffQtDevice : public QObject
{
    Q_OBJECT
public:
    explicit SipPuffQtDevice(AACInputController* controller,
                             SipPuffManager* manager);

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
    AACInputController* controller;
    SipPuffManager*     m_manager;
};
