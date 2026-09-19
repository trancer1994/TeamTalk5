#include "SipPuffHidDevice.h"
#include "SipPuffManager.h"
#include "HidReport.h"

SipPuffHidDevice::SipPuffHidDevice(AACInputController* c,
                                   SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
}

void SipPuffHidDevice::onReport(const HidReport& r)
{
    if (r.sipValue > 0)
        m_manager->handleRawSip(r.sipValue);

    if (r.puffValue > 0)
        m_manager->handleRawPuff(r.puffValue);

    if (r.sipHoldValue > 0)
        m_manager->handleRawSipHold(r.sipHoldValue);

    if (r.puffHoldValue > 0)
        m_manager->handleRawPuffHold(r.puffHoldValue);
}
