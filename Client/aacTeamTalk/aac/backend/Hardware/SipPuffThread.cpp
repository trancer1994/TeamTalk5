#include "SipPuffThread.h"
#include "SipPuffManager.h"

SipPuffThread::SipPuffThread(AACInputController* c,
                             SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
}

void SipPuffThread::run()
{
    while (!isInterruptionRequested()) {
        SipPuffEvent event = readSipPuffEvent();

        switch (event) {
            case SipPuffEvent::Sip:
                m_manager->handleRawSip(100);
                break;

            case SipPuffEvent::Puff:
                m_manager->handleRawPuff(100);
                break;

            case SipPuffEvent::SipHold:
                m_manager->handleRawSipHold(100);
                break;

            case SipPuffEvent::PuffHold:
                m_manager->handleRawPuffHold(100);
                break;
        }
    }
}
