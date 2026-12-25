#pragma once
#include "AACInputController.h"

class SipPuffManager;
#include <QByteArray>

class SipPuffBle
{
public:
    explicit SipPuffBle(AACInputController* controller,
                        SipPuffManager* manager);

    void onCharacteristicChanged(const QByteArray& data);

private:
    AACInputController* controller;
    SipPuffManager*     m_manager;
};
