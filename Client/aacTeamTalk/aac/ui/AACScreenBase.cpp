#include "AACScreenBase.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include <QKeyEvent>

AACScreenBase::AACScreenBase(AACAccessibilityManager* aac,
                             QWidget* parent)
    : QWidget(parent)
    , m_aac(aac)
{
    setObjectName("AACScreenBase");
setFocusPolicy(Qt::NoFocus);
}

void AACScreenBase::setScreenTitle(const QString& title)
{
    m_title = title;
    setAccessibleName(title);
}

void AACScreenBase::emitInitialTitle()
{
    emit requestTitleChange(m_title);
}

void AACScreenBase::keyPressEvent(QKeyEvent* e)
{
    if (!m_aac) {
        QWidget::keyPressEvent(e);
        return;
    }

    const auto modes = m_aac->modes();

    // --- F1: contextual help ---
    if (e->key() == Qt::Key_F1) {
        if (modes.scanning || modes.dwell)
            return;

        if (m_aac->earcons())
            m_aac->earcons()->help();

QString help = contextualHelp();

// If helpMode is on, override with AAC metadata for focused widget
if (m_aac->modes().helpMode) {
    QWidget* f = m_aac->focusManager()->current();
    if (f && m_aac->registry()) {
        AACElementMetadata md = m_aac->registry()->metadata(f);
        if (!md.helpText.isEmpty())
            help = md.helpText;
    }
}

m_aac->speechEngine()->speak(help);

        return;
    }

    // --- F12: screen-level help ---
    if (e->key() == Qt::Key_F12) {
        if (modes.scanning || modes.dwell)
            return;

        if (m_aac->earcons())
            m_aac->earcons()->help();

        if (m_aac->speechEngine())
            m_aac->speechEngine()->speak(screenLevelHelp());

        return;
    }

    // --- Escape: go back ---
    if (e->key() == Qt::Key_Escape) {
        if (modes.scanning || modes.dwell)
            return;

        if (m_aac->earcons())
            m_aac->earcons()->back();

        emit requestTitleChange(QString());
        return;
    }

    QWidget::keyPressEvent(e);
}
bool AACScreenBase::event(QEvent* ev)
{
    if (ev->type() == QEvent::FocusIn || ev->type() == QEvent::FocusOut)
        return true; // swallow completely
    return QWidget::event(ev);
}
bool AACScreenBase::focusNextPrevChild(bool)
{
    return false;
}
void AACScreenBase::mousePressEvent(QMouseEvent* e)
{
    clearFocus();
    QWidget::mousePressEvent(e);
}
void AACScreenBase::focusInEvent(QFocusEvent* e)
{
    clearFocus();
    e->ignore();
}
