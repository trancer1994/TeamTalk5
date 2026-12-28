#include "SipPuffBle.h"
#include "SipPuffManager.h"

#include <cctype>

SipPuffBle::SipPuffBle(AACInputController* c, SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
}

// The device sends a word, such as "sip". A number after it, such as "sip 60", is how strong
// it was. Without one it is at full strength.
void SipPuffBle::onCharacteristicChanged(const QByteArray& data)
{
    QByteArray message = data;
    while (message.endsWith('\0')) // some devices end with one
        message.chop(1);
    message = message.trimmed();

    qsizetype letters = 0;
    while (letters < message.size() && isalpha(static_cast<unsigned char>(message.at(letters))))
        ++letters;
    const QByteArray word = message.left(letters);

    int strength = 100;
    const QByteArray number = message.mid(letters).trimmed();
    if (!number.isEmpty()) {
        bool good = false;
        strength = number.toInt(&good);
        if (!good)
            return; // not something we know
    }

    if (word == "sip")
        m_manager->handleRawSip(strength);
    else if (word == "puff")
        m_manager->handleRawPuff(strength);
    else if (word == "sipHold")
        m_manager->handleRawSipHold(strength);
    else if (word == "puffHold")
        m_manager->handleRawPuffHold(strength);
}
