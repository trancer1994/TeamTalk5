#pragma once
#include "AACInputController.h"
#include <QByteArray>

class SipPuffBle
{
public:
    explicit SipPuffBle(AACInputController* controller);

    void onCharacteristicChanged(const QByteArray& data);

private:
    AACInputController* controller;
};
