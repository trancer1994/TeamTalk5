#include "SipPuffSerial.h"
#include "SipPuffManager.h"

SipPuffSerial::SipPuffSerial(AACInputController* c,
                             SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
}

void SipPuffSerial::onByte(uint8_t b)
{
    int raw = static_cast<int>(b);

    switch (b) {
        case 0x01: m_manager->handleRawSip(raw); break;
        case 0x02: m_manager->handleRawPuff(raw); break;
        case 0x03: m_manager->handleRawSipHold(raw); break;
        case 0x04: m_manager->handleRawPuffHold(raw); break;
    }
}
