#pragma once
#include "AACInputController.h"

class SipPuffManager;
#include <stdint.h>

class SipPuffSerial
{
public:
    explicit SipPuffSerial(AACInputController* controller,
                           SipPuffManager* manager);

    void onByte(uint8_t b);

private:
    AACInputController* controller;
    SipPuffManager*     m_manager;
};
