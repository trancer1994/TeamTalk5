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
    // The byte says what happened, not how strong it was, so each one is at full strength
    const int full = 100;

    switch (b) {
        case 0x01: m_manager->handleRawSip(full); break;
        case 0x02: m_manager->handleRawPuff(full); break;
        case 0x03: m_manager->handleRawSipHold(full); break;
        case 0x04: m_manager->handleRawPuffHold(full); break;
    }
}
