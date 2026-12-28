#include "AACSipPuffConfigScreen.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACSlider.h"
#include <QFormLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QScopedValueRollback>

AACSipPuffConfigScreen::AACSipPuffConfigScreen(AACAccessibilityManager* aac,
                                               QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_mapping(aac->modes().sipPuffMapping)
{
    setScreenTitle(tr("Sip-and-Puff Settings"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    QVBoxLayout* layout = AACPagedArea::fill(this, aac);

    // The name and its slider always stay together on the same screenful
    auto addSlider = [this, layout](const QString& name, AACSlider* slider) {
        slider->setMinimumHeight(AACPagedArea::KeyHeight);
        auto* label = new QLabel(name, this);
        label->setWordWrap(true);
        auto* form = new QFormLayout();
        form->setContentsMargins(0, 0, 0, 0);
        form->setSpacing(4);
        form->setRowWrapPolicy(QFormLayout::WrapAllRows);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->addRow(label, slider);
        layout->addLayout(form);
    };

    // --- SIP THRESHOLD SLIDER ---
    auto* sipSlider = new AACSlider(Qt::Horizontal, aac, this);
    sipSlider->setRange(1, 100);
    sipSlider->setValue(aac->modes().sipThreshold);

    sipSlider->setAccessibleName(tr("Sip sensitivity"));
    sipSlider->setAccessibleDescription(tr("Adjust how strong a sip must be to activate."));
    sipSlider->setToolTip(tr("Lower values make sip activation easier."));

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Sip sensitivity");
        md.helpText = tr("Adjust how strong a sip must be to activate.");
        md.speechText = tr("Sip sensitivity");
        aac->registry()->setMetadata(sipSlider, md);
    }

    m_sip = sipSlider;
    addSlider(tr("Sip sensitivity"), sipSlider);

    // --- PUFF THRESHOLD SLIDER ---
    auto* puffSlider = new AACSlider(Qt::Horizontal, aac, this);
    puffSlider->setRange(1, 100);
    puffSlider->setValue(aac->modes().puffThreshold);

    puffSlider->setAccessibleName(tr("Puff sensitivity"));
    puffSlider->setAccessibleDescription(tr("Adjust how strong a puff must be to activate."));
    puffSlider->setToolTip(tr("Lower values make puff activation easier."));

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Puff sensitivity");
        md.helpText = tr("Adjust how strong a puff must be to activate.");
        md.speechText = tr("Puff sensitivity");
        aac->registry()->setMetadata(puffSlider, md);
    }

    m_puff = puffSlider;
    addSlider(tr("Puff sensitivity"), puffSlider);

    for (AACSlider* slider : {m_sip, m_puff})
        connect(slider, &AACSlider::valueChanged, this, &AACSipPuffConfigScreen::save);

    // --- MAPPING OPTIONS ---
    auto addMapping = [&](const QString& text,
                          const QString& accessibleName,
                          const QString& accessibleDescription,
                          const QString& helpText,
                          SipPuffMapping mapping)
    {
        auto* btn = new AACKeyButton(text, aac, this);

        btn->setAccessibleName(accessibleName);
        btn->setAccessibleDescription(accessibleDescription);
        btn->setToolTip(helpText);

        if (aac->registry()) {
            AACElementMetadata md;
            md.label = accessibleName;
            md.helpText = helpText;
            md.speechText = accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        layout->addWidget(btn);

        connect(btn, &AACKeyButton::keyActivated, this, [this, accessibleName, mapping]() {
            m_mapping = mapping;
            showChoice();
            save();
            // All of it, because pressing quickly cuts off the name AACFocus was saying
            if (m_aac->speechEngine())
                m_aac->speechEngine()->speakValue(tr("%1, chosen").arg(accessibleName), QString());
        });
        m_choices << Choice{btn, text, accessibleName, mapping};
    };

    addMapping(tr("Sip = next, Puff = activate"),
               tr("Sip next, Puff activate"),
               tr("Sip moves to the next item. Puff activates the item."),
               tr("Choose this if you want sip to move and puff to activate."),
               SipPuffMapping::SipNext_PuffActivate);

    addMapping(tr("Sip = activate, Puff = cancel"),
               tr("Sip activate, Puff cancel"),
               tr("Sip activates the item. Puff cancels or backs out."),
               tr("Choose this if you want sip to activate and puff to cancel."),
               SipPuffMapping::SipActivate_PuffCancel);

    addMapping(tr("Sip = next, Puff = cancel"),
               tr("Sip next, Puff cancel"),
               tr("Sip moves to the next item. Puff cancels or backs out."),
               tr("Choose this if you want sip to move and puff to cancel."),
               SipPuffMapping::SipNext_PuffCancel);

    addMapping(tr("Sip = activate, Puff = activate"),
               tr("Sip activate, Puff activate"),
               tr("Both sip and puff activate the item."),
               tr("Choose this if you want both sip and puff to activate."),
               SipPuffMapping::SipActivate_PuffActivate);
    showChoice();

    // Back is last, as on every screen
    auto* back = new AACKeyButton(tr("Back"), aac, this);
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    layout->addWidget(back);
    layout->addStretch();

    // "Keep this setting?" can put the old strengths back while this is open
    connect(aac, &AACAccessibilityManager::modesChanged, this, &AACSipPuffConfigScreen::onModesChanged);
}

void AACSipPuffConfigScreen::save()
{
    if (!m_syncing)
        emit sipPuffConfigured(m_sip->value(), m_puff->value(), m_mapping);
}

void AACSipPuffConfigScreen::onModesChanged(const AACModeFlags& modes)
{
    // Showing the settings must not send them back half way through
    QScopedValueRollback<bool> syncing(m_syncing, true);
    m_sip->setValue(modes.sipThreshold);
    m_puff->setValue(modes.puffThreshold);
    if (m_mapping != modes.sipPuffMapping) {
        m_mapping = modes.sipPuffMapping;
        showChoice();
    }
}

// The one that is chosen says so in words, not only by its look
void AACSipPuffConfigScreen::showChoice()
{
    for (const Choice& choice : std::as_const(m_choices)) {
        const bool chosen = choice.mapping == m_mapping;
        const QString name = chosen ? tr("%1, chosen").arg(choice.name) : choice.name;
        choice.key->setAccessibleName(name);
        choice.key->setText(chosen ? QStringLiteral("✓ ") + choice.text : choice.text);
        if (m_aac->registry()) {
            AACElementMetadata md = m_aac->registry()->metadata(choice.key);
            md.label = name;
            m_aac->registry()->setMetadata(choice.key, md);
        }
    }
}
