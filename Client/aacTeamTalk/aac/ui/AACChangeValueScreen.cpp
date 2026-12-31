#include "AACChangeValueScreen.h"
#include "AACComboBox.h"
#include "AACEarconRouter.h"
#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACSlider.h"

#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>

AACChangeValueScreen::AACChangeValueScreen(QWidget* control, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_slider(qobject_cast<AACSlider*>(control))
    , m_list(qobject_cast<AACComboBox*>(control))
{
    if (aac->registry())
        m_name = aac->registry()->nameOf(control);
    setScreenTitle(m_name);

    QVBoxLayout* column = AACPagedArea::fill(this, aac);
    if (m_slider)
        addSlider(column);
    else
        addChoices(column);

    auto* back = new AACKeyButton(tr("Back"), aac, this);
    back->setAccessibleDescription(tr("Goes back to the settings."));
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    column->addWidget(back);
    column->addStretch();
}

void AACChangeValueScreen::addSlider(QVBoxLayout* column)
{
    m_value = new QLabel(this);
    m_value->setWordWrap(true);
    m_value->setProperty("aacBlockTitle", true);
    column->addWidget(m_value);
    showValue();
    // It can change by itself too, such as when a strength is put back
    connect(m_slider, &AACSlider::valueChanged, this, &AACChangeValueScreen::showValue);

    for (const bool more : {true, false}) {
        //: A key that makes a value higher, such as the volume
        auto* key = new AACKeyButton(more ? tr("More") : /*: A key that makes a value lower, such as the volume */ tr("Less"), m_aac, this);
        connect(key, &AACKeyButton::keyActivated, this, [this, more]() { change(more); });
        column->addWidget(key);
    }
}

void AACChangeValueScreen::addChoices(QVBoxLayout* column)
{
    QList<QWidget*> keys;
    for (int i = 0; m_list && i < m_list->count(); ++i) {
        const QString text = m_list->itemText(i);
        const bool chosen = i == m_list->currentIndex();
        auto* key = new AACKeyButton(chosen ? QStringLiteral("✓ ") + text : text, m_aac, this);
        key->setWordWrap(true);
        //: %1 is a choice in a list. It is the one in use now.
        key->setAccessibleName(chosen ? tr("%1, chosen").arg(text) : text);
        connect(key, &AACKeyButton::keyActivated, this, [this, i, text]() { choose(i, text); });
        keys << key;
        if (chosen)
            m_chosenKey = key;
    }

    // Long lists, such as languages, have four beside each other, or two, where their words fit
    constexpr int few = 8;
    auto* area = findChild<AACPagedArea*>();
    if (keys.size() <= few) {
        for (QWidget* key : std::as_const(keys))
            column->addWidget(key);
        return;
    }
    for (int i = 0; i < keys.size(); i += 4) {
        QList<QWidget*> row;
        for (int k = i; k < qMin(i + 4, int(keys.size())); k += 2)
            row << (k + 1 < keys.size() ? area->pair(keys.at(k), keys.at(k + 1), 0) : keys.at(k));
        area->addRow(row);
    }
}

QString AACChangeValueScreen::contextualHelp() const
{
    if (m_slider)
        //: %1 is the name of a setting and %2 is its value. More, Less and Back are keys.
        return tr("%1 is %2. Press More or Less to change it, and Back when it is right.").arg(m_name, value());
    //: %1 is the name of a setting. Back is a key.
    return tr("%1. Press the one you want, or Back to change nothing.").arg(m_name);
}

void AACChangeValueScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    if (m_said)
        return;
    m_said = true;
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        if (m_chosenKey)
            m_aac->focusManager()->focusOn(m_chosenKey);
        //: The name of a setting and its value
        say(value().isEmpty() ? m_name : tr("%1, %2").arg(m_name, value()));
    });
}

int AACChangeValueScreen::nextValue(int value, int lowest, int highest, int single, bool more)
{
    single = qMax(1, single);
    const int step = qMax(1, qRound((highest - lowest) / 20.0 / single)) * single;
    const double steps = double(value) / step;
    const int next = more ? int(std::floor(steps)) + 1 : int(std::ceil(steps)) - 1;
    return qBound(lowest, next * step, highest);
}

void AACChangeValueScreen::change(bool more)
{
    if (!m_slider)
        return;
    const int before = m_slider->value();
    m_slider->setValue(nextValue(before, m_slider->minimum(), m_slider->maximum(), m_slider->singleStep(), more));
    if (m_slider->value() == before) {
        //: %1 is a value that cannot go any higher
        say(more ? tr("%1, the highest").arg(value()) : /*: %1 is a value that cannot go any lower */ tr("%1, the lowest").arg(value()));
        return;
    }
    if (m_aac->earcons())
        m_aac->earcons()->adjust();
    // Afterwards, so that a slider for the voice is heard in the voice it has just made
    QTimer::singleShot(0, this, [this]() { say(value()); });
}

void AACChangeValueScreen::choose(int index, const QString& text)
{
    // The list can have changed meanwhile, such as when a sound device is unplugged
    if (m_list && m_list->itemText(index) == text)
        m_list->setCurrentIndex(index);
    if (m_aac->earcons())
        m_aac->earcons()->confirm();
    close();
}

QString AACChangeValueScreen::value() const
{
    const QWidget* control = m_slider ? static_cast<QWidget*>(m_slider) : m_list;
    return control ? control->property("aacValue").toString() : QString();
}

void AACChangeValueScreen::showValue()
{
    if (m_slider)
        //: The name of a setting and its value
        m_value->setText(tr("%1: %2").arg(m_name).arg(m_slider->value()));
}

void AACChangeValueScreen::say(const QString& text)
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}
