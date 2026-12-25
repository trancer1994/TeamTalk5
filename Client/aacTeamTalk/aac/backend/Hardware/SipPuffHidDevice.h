#pragma once
#include "AACInputController.h"
#include "HidReport.h"

class SipPuffManager;

class SipPuffHidDevice
{
public:
    explicit SipPuffHidDevice(AACInputController* controller,
                              SipPuffManager* manager);

    void onReport(const HidReport& r);

private:
    AACInputController* controller;
    SipPuffManager*     m_manager;
};
