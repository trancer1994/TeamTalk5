#include "SipPuffBle.h"
#include "SipPuffManager.h"

SipPuffBle::SipPuffBle(AACInputController* c, SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
}

void SipPuffBle::onCharacteristicChanged(const QByteArray& data)
{
    // Convert BLE payload to integer raw value
    int raw = data.toInt();

    if (data.startsWith("sip")) {
        m_manager->handleRawSip(raw);
        return;
    }

    if (data.startsWith("puff")) {
        m_manager->handleRawPuff(raw);
        return;
    }

    if (data.startsWith("sipHold")) {
        m_manager->handleRawSipHold(raw);
        return;
    }

    if (data.startsWith("puffHold")) {
        m_manager->handleRawPuffHold(raw);
        return;
    }
}
