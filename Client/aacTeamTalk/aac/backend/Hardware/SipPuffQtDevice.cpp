#include "SipPuffQtDevice.h"
#include "SipPuffManager.h"

SipPuffQtDevice::SipPuffQtDevice(AACInputController* c,
                                 SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
    connect(this, &SipPuffQtDevice::sip,     this, &SipPuffQtDevice::onSip);
    connect(this, &SipPuffQtDevice::puff,    this, &SipPuffQtDevice::onPuff);
    connect(this, &SipPuffQtDevice::sipHold, this, &SipPuffQtDevice::onSipHold);
    connect(this, &SipPuffQtDevice::puffHold,this, &SipPuffQtDevice::onPuffHold);
}

void SipPuffQtDevice::onSip()      { m_manager->handleRawSip(100); }
void SipPuffQtDevice::onPuff()     { m_manager->handleRawPuff(100); }
void SipPuffQtDevice::onSipHold()  { m_manager->handleRawSipHold(100); }
void SipPuffQtDevice::onPuffHold() { m_manager->handleRawPuffHold(100); }
