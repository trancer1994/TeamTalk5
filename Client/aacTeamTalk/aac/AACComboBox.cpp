#include "AACComboBox.h"
#include "AACElementRegistry.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACFramework.h"

#include <QEnterEvent>
#include <QFocusEvent>

AACComboBox::AACComboBox(AACAccessibilityManager* aac,
                         QWidget* parent)
    : QComboBox(parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::StrongFocus);
}

void AACComboBox::enterEvent(QEnterEvent* event)
{
    QComboBox::enterEvent(event);

    emit hovered(this);

    if (!m_aac)
        return;

    // --- AAC metadata speech ---
    if (m_aac->registry()) {
        auto md = m_aac->registry()->metadata(this);
        if (!md.helpText.isEmpty() &&
            m_aac->speechEngine() &&
            !m_aac->modes().fatigueMode)
        {
            m_aac->speechEngine()->speakNotification(md.helpText);
        }
    }

    // --- Dwell activation ---
    if (m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        m_aac->inputController()->startDwellOn(this);
    }
}

void AACComboBox::focusInEvent(QFocusEvent* event)
{
    emit focused();
    QComboBox::focusInEvent(event);
}
