#include "AACScreenBase.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QAccessible>
#include <QElapsedTimer>
#include <QGraphicsOpacityEffect>
#include <QKeyEvent>
#include <QLayout>
#include <QStyle>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

AACScreenBase::AACScreenBase(AACAccessibilityManager* aac,
                             QWidget* parent)
    : QWidget(parent)
    , m_aac(aac)
    , m_manager(aac)
{
    setObjectName("AACScreenBase");
setFocusPolicy(Qt::NoFocus);
}

AACScreenBase::~AACScreenBase()
{
    closeForAAC();
}

void AACScreenBase::registerInteractive(QWidget* w, bool primary)
{
    if (!w)
        return;
    if (!m_registered.contains(w))
        m_registered << w;
    if (primary && !m_registeredPrimary.contains(w))
        m_registeredPrimary << w;
    w->installEventFilter(this);
}

static QList<QWidget*> stillThere(const QList<QPointer<QWidget>>& controls)
{
    QList<QWidget*> out;
    for (const auto& w : controls)
        if (w)
            out << w;
    return out;
}

QList<QWidget*> AACScreenBase::interactiveWidgets() const
{
    return stillThere(m_registered);
}

QList<QWidget*> AACScreenBase::primaryWidgets() const
{
    return stillThere(m_registeredPrimary);
}

void AACScreenBase::showAsHeading(QLabel* label, bool heading)
{
    if (label->property("aacBlockTitle").toBool() == heading)
        return;
    label->setProperty("aacBlockTitle", heading); // for aac-highcontrast.qss
    label->style()->unpolish(label);
    label->style()->polish(label);
}

QLayout* AACScreenBase::rootLayout() const
{
    // Where the labels are, so that Large targets enlarges them too
    if (const auto* area = findChild<AACPagedArea*>(QString(), Qt::FindDirectChildrenOnly))
        return area->column();
    return layout();
}

//
// Ultra-Minimal Mode
//
AACKeyButton* AACScreenBase::makeMoreKey()
{
    //: A key that shows the controls that are hidden
    m_moreKey = new AACKeyButton(tr("More"), m_manager, this);
    m_moreKey->setObjectName("moreKey");
    m_moreKey->hide();
    connect(m_moreKey, &AACKeyButton::keyActivated, this, &AACScreenBase::toggleMore);
    return m_moreKey;
}

QList<QWidget*> AACScreenBase::extraWidgets() const
{
    const QList<QWidget*> primary = primaryWidgets();
    QList<QWidget*> out;
    for (QWidget* w : interactiveWidgets())
        if (w && w != m_moreKey && !primary.contains(w))
            out << w;
    return out;
}

void AACScreenBase::setUltraMinimal(bool on)
{
    if (!m_moreKey)
        return;
    if (!on)
        m_moreOpen = false;

    // Not the ones that the screen itself has hidden
    QList<QPointer<QWidget>> extras;
    for (QWidget* w : extraWidgets())
        if (w && (m_tuckedAway.contains(w) || !w->isHidden()))
            extras << w;
    // Swapping one control for a More key would not make anything simpler
    const bool more = on && extras.size() > 1;

    const QList<QPointer<QWidget>> before = std::exchange(
        m_tuckedAway, more && !m_moreOpen ? extras : QList<QPointer<QWidget>>());
    bool changed = more == m_moreKey->isHidden();
    for (const auto& w : before) {
        if (w && !m_tuckedAway.contains(w)) {
            w->show();
            changed = true;
        }
    }
    for (const auto& w : std::as_const(m_tuckedAway)) {
        if (!w->isHidden()) {
            w->hide();
            changed = true;
        }
    }
    //: A key that hides the extra controls again
    m_moreKey->setText(m_moreOpen ? tr("Less") : tr("More"));
    m_moreKey->setAccessibleDescription(m_moreOpen ? tr("Hides the extra controls again.")
                                                   : tr("Shows the controls that Ultra-minimal mode hides."));
    m_moreKey->setProperty("aacMoreOpen", m_moreOpen); // then the help need not mention it
    m_moreKey->setVisible(more);
    if (changed && isVisible() && m_manager && m_manager->focusManager())
        m_manager->focusManager()->controlsChanged();
}

void AACScreenBase::setWanted(QWidget* control, bool wanted)
{
    m_tuckedAway.removeAll(control);
    control->setVisible(wanted);
}

// While it is hidden there is nothing to do. It catches up when it opens.
void AACScreenBase::updateExtras()
{
    if (isVisible() && m_manager)
        setUltraMinimal(m_manager->modes().ultraMinimal);
}

void AACScreenBase::toggleMore()
{
    if (!m_manager)
        return;
    const QList<QPointer<QWidget>> shown = m_tuckedAway;
    m_moreOpen = !m_moreOpen;
    updateExtras();

    // They start at what is new. In a list, such as of messages, they stay here and go to the one
    // they want.
    const auto inList = [this](const QWidget* w) {
        for (; w && w != this; w = w->parentWidget())
            if (w->property("aacList").isValid())
                return true;
        return false;
    };
    for (const auto& w : shown) {
        if (m_moreOpen && w && w->isVisible() && !inList(w)) {
            m_manager->focusManager()->focusOn(w);
            return;
        }
    }
    if (m_manager->speechEngine() && (!m_manager->modes().fatigueMode || QAccessible::isActive()))
        m_manager->speechEngine()->speakNotification(m_moreOpen ? tr("More controls are shown") : tr("Fewer controls"));
}

void AACScreenBase::keepMoreOpen()
{
    m_comingBack = isVisible();
}

void AACScreenBase::applyVisualPulse(int strength)
{
    applyVisualPulseTo(this, strength);
}

void AACScreenBase::applyVisualPulseTo(QWidget* target, int strength)
{
    if (!target)
        return;

    // Quick typing or scanning must never flash. More than three times in a second can
    // cause a seizure.
    static QElapsedTimer sinceLast;
    if (sinceLast.isValid() && sinceLast.elapsed() < 400)
        return;
    sinceLast.start();

    const int duration = (strength == 1 ? 80 : strength == 2 ? 120 : 160);

    auto* eff = new QGraphicsOpacityEffect(target);
    eff->setOpacity(0.6); // dimmer for a moment, without fading, and it can still be read
    target->setGraphicsEffect(eff);
    QTimer::singleShot(duration, eff, &QObject::deleteLater);
}

bool AACScreenBase::eventFilter(QObject* obj, QEvent* event)
{
    auto* w = qobject_cast<QWidget*>(obj);
    AACInputController* input = m_manager ? m_manager->inputController() : nullptr;
    if (w && input) {
        if (event->type() == QEvent::Enter)
            input->startDwellOn(w);
        else if (event->type() == QEvent::Leave)
            input->stopDwellOn(w);
    }
    return QWidget::eventFilter(obj, event);
}

void AACScreenBase::openForAAC()
{
    if (!m_manager)
        return;
    // Screens that list their own controls get dwell too
    for (QWidget* w : interactiveWidgets())
        if (w)
            w->installEventFilter(this);
    if (m_manager->inputController())
        m_manager->inputController()->attachScreen(this);
    if (m_manager->layoutEngine())
        m_manager->layoutEngine()->applyLayout(this);
}

void AACScreenBase::closeForAAC()
{
    if (!m_manager)
        return;
    if (m_manager->inputController())
        m_manager->inputController()->detachScreen(this);
    if (m_manager->layoutEngine())
        m_manager->layoutEngine()->forgetScreen(this);
}

void AACScreenBase::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    openForAAC();
}

void AACScreenBase::hideEvent(QHideEvent* e)
{
    QWidget::hideEvent(e);
    if (!e->spontaneous() && !std::exchange(m_comingBack, false))
        m_moreOpen = false; // they have left
    const bool wasCurrent = m_manager && m_manager->layoutEngine()
                            && m_manager->layoutEngine()->currentScreen() == this;
    closeForAAC();
    if (!wasCurrent)
        return;

    // A screen inside another, such as the message history, gives way to the one around it
    for (QWidget* w = parentWidget(); w; w = w->parentWidget()) {
        if (auto* outer = qobject_cast<AACScreenBase*>(w)) {
            if (outer->isVisible())
                outer->openForAAC();
            return;
        }
    }
}

void AACScreenBase::closeEvent(QCloseEvent* e)
{
    QWidget::closeEvent(e);
    if (e->isAccepted())
        emit closed();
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

m_aac->speechEngine()->speakAtOnce(help);

        return;
    }

    // --- F12: screen-level help ---
    if (e->key() == Qt::Key_F12) {
        if (modes.scanning || modes.dwell)
            return;

        if (m_aac->earcons())
            m_aac->earcons()->help();

        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakAtOnce(screenLevelHelp());

        return;
    }

    // --- Escape: go back ---
    if (e->key() == Qt::Key_Escape) {
        if (modes.scanning || modes.dwell)
            return;

        if (m_aac->earcons())
            m_aac->earcons()->navBack();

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
