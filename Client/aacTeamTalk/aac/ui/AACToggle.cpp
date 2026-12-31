#include "AACToggle.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include <QAccessible>
#include <QMetaMethod>
#include <QStyle>

AACToggle::AACToggle(AACAccessibilityManager* mgr, QWidget* parent)
    : AACKeyButton("", mgr, parent)
    , m_mgr(mgr)
{
    setProperty("aacToggle", true);
    applyVisualState();
}

void AACToggle::setChecked(bool on)
{
    if (m_checked == on)
        return;

    m_checked = on;
    applyVisualState();

    QAccessible::State changed;
    changed.checked = true;
    QAccessibleStateChangeEvent event(this, changed);
    QAccessible::updateAccessibility(&event);

    emit toggled(on);
}

void AACToggle::setDangerLevel(DangerLevel level)
{
    m_danger = level;
    setDeepWell(level == DangerLevel::Dangerous);
    setProperty("aacDangerLevel", static_cast<int>(level));
    restyle();
}

void AACToggle::setRole(AACRoleHelper::AACRole role)
{
    m_role = role;
    setProperty("aacRole", static_cast<int>(role));
    restyle();
}

void AACToggle::setSpeechDescription(const QString& desc)
{
    m_speechDescription = desc;
}

void AACToggle::setHelpText(const QString& help)
{
    m_helpText = help;
    setToolTip(help);
}

void AACToggle::onActivated()
{
    bool targetState = !m_checked;
    requestToggle(targetState);
}

// Holding a dangerous setting confirms it
bool AACToggle::hasLongPress() const
{
    return m_danger == DangerLevel::Dangerous || AACKeyButton::hasLongPress();
}

void AACToggle::onDeepWellTriggered()
{
    if (m_danger == DangerLevel::Dangerous)
        confirmToggle(!m_checked);
}

void AACToggle::confirmToggle(bool targetState)
{
    setChecked(targetState);
    playFeedbackOnConfirm(targetState);
    speakToggle(targetState);
    emit activated(targetState);
}

void AACToggle::requestToggle(bool targetState)
{
    if (m_asksFirst) {
        emit changeRequested(targetState);
        return;
    }

    // Dwelling on a dangerous setting confirms it, the same as holding it
    if (m_danger == DangerLevel::Normal
        || (m_danger == DangerLevel::Dangerous && m_mgr->modes().dwell)) {
        confirmToggle(targetState);
        return;
    }

    // Anything else asks "are you sure?". Never leave the person wondering why nothing changed.
    if (!isSignalConnected(QMetaMethod::fromSignal(&AACToggle::dialogRequested)) && m_mgr->speechEngine()) {
        const QString why = m_danger == DangerLevel::Dangerous
            ? tr("Not changed. Hold to confirm.") : tr("Not changed. This needs confirming.");
        m_mgr->speechEngine()->speakNotification(why);
    }
    emit dialogRequested(targetState);
}

// Only for looking at. Screen readers get the name and the state separately.
QString AACToggle::shownWords() const
{
    //: %1 is the name of a setting
    return m_checked ? tr("%1: On").arg(text()) : /*: %1 is the name of a setting */ tr("%1: Off").arg(text());
}

QString AACToggle::longestWords() const
{
    const QString on = tr("%1: On").arg(text());
    const QString off = tr("%1: Off").arg(text());
    return fontMetrics().horizontalAdvance(on) > fontMetrics().horizontalAdvance(off) ? on : off;
}

// The stylesheet looks at the properties. Before the toggle is shown there is nothing to do yet,
// and it would lose the size its screen gives it.
void AACToggle::restyle()
{
    if (!testAttribute(Qt::WA_WState_Polished))
        return;
    style()->unpolish(this);
    style()->polish(this);
}

void AACToggle::applyVisualState()
{
    setProperty("aacOn", m_checked);
    restyle();
    update();
}

void AACToggle::playFeedbackOnConfirm(bool newState)
{
    auto* fb = m_mgr->feedbackEngine();
    auto* earcons = m_mgr->earcons();

    switch (m_role) {
    case AACRoleHelper::AACRole::SafetyToggle:
        earcons->safetyChange();
        fb->hapticError();
        break;

    case AACRoleHelper::AACRole::TransportToggle:
        if (newState)
            earcons->transmitOn();
        else
            earcons->transmitOff();
        fb->hapticMedium();
        break;

    default:
        earcons->adjust();
        fb->hapticSoft();
        break;
    }
}

void AACToggle::speakToggle(bool newState)
{
    auto* speech = m_mgr->speechEngine();
    if (!speech)
        return;

    // A screen reader says that the control it is on has changed
    if (QAccessible::isActive() && AACFocusManager::hasFocus(this))
        return;

    QString phrase = m_speechDescription.isEmpty()
                     ? text()
                     : m_speechDescription;

    //: Said after the name of a setting, such as "Dwell on". Keep the space at the start.
    phrase += newState ? tr(" on") : /*: Said after the name of a setting, such as "Dwell off". Keep the space at the start. */ tr(" off");
    if (QAccessible::isActive())
        speech->speakNotification(phrase);
    else
        speech->speakScanningItem(phrase);
}
