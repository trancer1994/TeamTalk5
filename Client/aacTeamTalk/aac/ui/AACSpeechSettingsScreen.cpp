#include "AACSpeechSettingsScreen.h"
#include "AACTranslations.h"
#include "AACTextField.h"
#include <QLabel>
#include "AACKeyButton.h"
#include "AACComboBox.h"
#include "AACSlider.h"
#include "AACToggle.h"
#include "AACEarconRouter.h"
#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include "AACPagedArea.h"

#include <QAccessible>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QClipboard>
#include <QGuiApplication>
#include <QFile>
#include <QStandardPaths>
#include <QDir>
#include <QAbstractItemView>
#include <algorithm>

// ============================================================
// Utility
// ============================================================

static QString settingsPathForProfile(const QString &profileId)
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(base);
    return base + "/aacspeech_" + profileId + ".ini";
}

static QString exportPathForProfile(const QString &profileId)
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QDir().mkpath(base);
    return base + "/aacspeech_profile_" + profileId + ".json";
}

// The control's name, for screen readers and for AACFocus to say
static void nameControl(AACAccessibilityManager *aac, QWidget *control, const QString &name)
{
    control->setAccessibleName(name);
    if (aac && aac->registry()) {
        AACElementMetadata md = aac->registry()->metadata(control);
        md.label = name;
        aac->registry()->setMetadata(control, md);
    }
}

// A control with its name above it. They always stay together on the same screenful.
// besideWhenWide puts the name beside it where there is room for both.
static void addNamed(QVBoxLayout *column, AACAccessibilityManager *aac, const QString &name, QWidget *control,
                     bool besideWhenWide = false)
{
    nameControl(aac, control, name);
    control->setMinimumHeight(qMax(control->minimumHeight(), AACPagedArea::KeyHeight));
    auto *both = new QBoxLayout(QBoxLayout::TopToBottom);
    both->setProperty("aacTogether", true); // see AACPagedArea
    both->setProperty("aacBesideWhenWide", besideWhenWide);
    both->setContentsMargins(0, 0, 0, 0);
    both->setSpacing(4);
    auto *label = new QLabel(name, control->parentWidget());
    label->setWordWrap(true);
    both->addWidget(label);
    both->addWidget(control);
    column->addLayout(both);
}

// ============================================================
// Block Implementations (flat, AAC‑native)
// ============================================================

// ---------------- Identity Block ----------------

AACSpeechIdentityBlock::AACSpeechIdentityBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Voice identity"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    // AACFocus does not stop on what is only shown, so this says it
    auto *say = new AACKeyButton(tr("Say voice details"), m_aac, this);
    say->setAccessibleDescription(tr("Says your voice, its language, and the presets and voices you use most."));
    layout->addWidget(say);
    connect(say, &AACKeyButton::keyActivated, this, &AACSpeechIdentityBlock::sayDetailsRequested);

    auto *form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(4);

    m_voiceNameLabel = new QLabel("-", this);
    m_localeLabel    = new QLabel("-", this);
    m_engineLabel    = new QLabel("-", this);
    m_categoryLabel  = new QLabel("-", this);

    m_notesEdit = new AACTextField(aac, this);
    m_notesEdit->setSeveralLines(true);
m_notesEdit->setInputMethodHints(Qt::ImhNoPredictiveText);
m_notesEdit->setFixedHeight(80);
    m_notesEdit->setHint(tr("Identity notes…"));

    form->addRow(tr("Voice:"),   m_voiceNameLabel);
    //: The language and country of a voice, such as English (United Kingdom)
    form->addRow(tr("Language:"), m_localeLabel);
    //: The part of the computer that makes the speech, such as SAPI 5
    form->addRow(tr("Engine:"),  m_engineLabel);
    form->addRow(tr("Category:"),m_categoryLabel);
    form->setProperty("aacAboveWhenNarrow", true); // see AACPagedArea
    layout->addLayout(form);
    addNamed(layout, m_aac, tr("Notes"), m_notesEdit);
    connect(m_notesEdit, &AACTextField::textEdited, this, &AACSpeechIdentityBlock::notesEdited);
}

void AACSpeechIdentityBlock::setCurrentVoiceInfo(const QString &name,
                                                 const QString &locale,
                                                 const QString &engine,
                                                 const QString &category)
{
    m_voiceNameLabel->setText(name);
    m_localeLabel->setText(locale);
    m_engineLabel->setText(engine);
    m_categoryLabel->setText(category);
}

// What a form shows, such as "Voice: Hazel". Something that is not known is left out.
static QStringList shownIn(const QWidget *block)
{
    QStringList out;
    const auto *form = block->findChild<QFormLayout*>();
    for (int i = 0; form && i < form->rowCount(); ++i) {
        const auto *name = qobject_cast<QLabel*>(form->itemAt(i, QFormLayout::LabelRole)->widget());
        const auto *value = qobject_cast<QLabel*>(form->itemAt(i, QFormLayout::FieldRole)->widget());
        if (name && value && !value->text().isEmpty() && value->text() != QLatin1String("-"))
            out << name->text() + QLatin1Char(' ') + value->text();
    }
    return out;
}

QStringList AACSpeechIdentityBlock::details() const
{
    return shownIn(this);
}

void AACSpeechIdentityBlock::setIdentityNotes(const QString &notes)
{
    m_notesEdit->setText(notes);
}

QString AACSpeechIdentityBlock::identityNotes() const
{
    return m_notesEdit->text();
}

// ---------------- Presets Block ----------------

AACSpeechPresetsBlock::AACSpeechPresetsBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_presetCombo = new AACComboBox(m_aac, this);
    m_presetDescription = new QLabel("-", this);
    m_presetDescription->setWordWrap(true);

    //: A group of speech settings that can be used together
    addNamed(layout, m_aac, tr("Preset"), m_presetCombo, true);
    layout->addWidget(m_presetDescription);

    connect(m_presetCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(onPresetComboChanged(int)));
}

void AACSpeechPresetsBlock::populatePresets(const AACPresetEngine &engine)
{
    m_presetCombo->clear();
    for (int i = 0; i < engine.presetCount(); ++i)
        m_presetCombo->addItem(AACSpeechSettingsScreen::tr(engine.presetAt(i).label));
}

void AACSpeechPresetsBlock::setCurrentPresetIndex(int index)
{
    m_presetCombo->setCurrentIndex(index);
}

int AACSpeechPresetsBlock::currentPresetIndex() const
{
    return m_presetCombo->currentIndex();
}

void AACSpeechPresetsBlock::onPresetComboChanged(int index)
{
    emit presetChanged(index);
}

// ---------------- Voice Block ----------------

AACSpeechVoiceBlock::AACSpeechVoiceBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Voice selection"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_voiceCombo = new AACComboBox(m_aac, this);
    m_stabilityLabel = new QLabel("-", this);
    m_safeModeLabel = new QLabel("-", this);
    m_safeModeLabel->setStyleSheet("font-weight: bold;");
    m_recheckButton = new AACKeyButton(tr("Recheck voices"), m_aac, this);

    m_voiceCombo->setWordWrap(true); // the names of voices can be long
    m_stabilityLabel->setWordWrap(true);
    m_safeModeLabel->setWordWrap(true);
    addNamed(layout, m_aac, tr("Voice"), m_voiceCombo);
    layout->addWidget(m_stabilityLabel);
    layout->addWidget(m_safeModeLabel);
    layout->addWidget(m_recheckButton);

    connect(m_voiceCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(onVoiceComboChanged(int)));
    connect(m_recheckButton, &AACKeyButton::keyActivated,
            this, &AACSpeechVoiceBlock::onRecheckClicked);
}

void AACSpeechVoiceBlock::setVoices(const QVector<AACVoiceResolver::VoiceInfo> &infos)
{
    m_voiceCombo->clear();
    for (const auto &info : infos)
        m_voiceCombo->addItem(info.label);
}

void AACSpeechVoiceBlock::setHasVoices(bool has)
{
    if (!has)
        m_safeModeLabel->setText(tr("No voices available"));
    else
        m_safeModeLabel->clear();
}

void AACSpeechVoiceBlock::setCurrentVoiceIndex(int index)
{
    m_voiceCombo->setCurrentIndex(index);
}

int AACSpeechVoiceBlock::currentVoiceIndex() const
{
    return m_voiceCombo->currentIndex();
}

void AACSpeechVoiceBlock::setStabilityInfo(int voiceCount, const QString &lastChange)
{
    m_stabilityLabel->setText(
        //: %1 is how many voices there are, %2 is a time
        tr("Voices: %1 | Last change: %2").arg(voiceCount).arg(lastChange));
}

void AACSpeechVoiceBlock::setSafeMode(bool safeMode, const QString &detail)
{
    if (safeMode)
        m_safeModeLabel->setText(detail);
    else
        m_safeModeLabel->clear();
}

void AACSpeechVoiceBlock::setLocked(bool locked)
{
    m_locked = locked;
    m_voiceCombo->setEnabled(!locked);
}

void AACSpeechVoiceBlock::onVoiceComboChanged(int index)
{
    if (m_locked) {
        m_voiceCombo->blockSignals(true);
        m_voiceCombo->setCurrentIndex(m_voiceCombo->currentIndex());
        m_voiceCombo->blockSignals(false);
        return;
    }
    emit voiceChanged(index);
}

void AACSpeechVoiceBlock::onRecheckClicked()
{
    emit recheckRequested();
}

// ---------------- Output Block ----------------

AACSpeechOutputBlock::AACSpeechOutputBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Where speech plays"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_combo = new AACComboBox(m_aac, this);
    m_combo->setWordWrap(true); // the names of devices can be long
    addNamed(layout, m_aac, tr("Speech output"), m_combo);
    m_combo->setAccessibleDescription(tr("Where you hear your speech and the app's sounds."));

    m_missingLabel = new QLabel(tr("It is not connected, so speech and sounds play where the computer plays sound. "
                                   "They go back when it is connected again."), this);
    m_missingLabel->setWordWrap(true);
    m_missingLabel->hide();
    layout->addWidget(m_missingLabel);

    m_lookAgain.setInterval(2000);
    connect(&m_lookAgain, &QTimer::timeout, this, &AACSpeechOutputBlock::showDevices);
    connect(m_combo, SIGNAL(currentIndexChanged(int)), this, SLOT(onDeviceChanged(int)));
    showDevices();
}

void AACSpeechOutputBlock::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    showDevices();
    m_lookAgain.start();
}

void AACSpeechOutputBlock::hideEvent(QHideEvent *event)
{
    m_lookAgain.stop();
    QWidget::hideEvent(event);
}

void AACSpeechOutputBlock::setDevice(const QString &id, const QString &name)
{
    m_device = id;
    m_deviceName = name;
    showDevices();
}

void AACSpeechOutputBlock::showDevices()
{
    if (m_combo->view()->isVisible())
        return; // somebody is choosing

    QList<AACOutputDevice> devices = AACSpeechOutput::devices();
    devices.prepend({ QString(), tr("Same as the computer") });
    int chosen = 0;
    while (chosen < devices.size() && devices.at(chosen).id != m_device)
        ++chosen;
    const bool missing = chosen == devices.size();
    if (missing)
        //: %1 is a loudspeaker or headphones
        devices.append({ m_device, tr("%1, not connected").arg(m_deviceName) });

    const QSignalBlocker quiet(m_combo); // showing the devices is not choosing one
    const auto same = [](const AACOutputDevice &a, const AACOutputDevice &b) {
        return a.id == b.id && a.name == b.name;
    };
    if (!std::equal(devices.cbegin(), devices.cend(), m_devices.cbegin(), m_devices.cend(), same)) {
        m_devices = devices;
        m_combo->clear();
        for (const AACOutputDevice &device : std::as_const(m_devices))
            m_combo->addItem(device.name);
    }
    m_combo->setCurrentIndex(chosen);
    m_missingLabel->setVisible(missing);
}

void AACSpeechOutputBlock::onDeviceChanged(int index)
{
    if (index < 0 || index >= m_devices.size() || m_devices.at(index).id == m_device)
        return;
    m_device = m_devices.at(index).id;
    m_deviceName = m_device.isEmpty() ? QString() : m_devices.at(index).name;
    m_missingLabel->hide();
    emit deviceChosen();
}

// ---------------- Shaping Block ----------------

AACSpeechShapingBlock::AACSpeechShapingBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_rateSlider = new AACSlider(Qt::Horizontal, m_aac, this);
    m_pitchSlider = new AACSlider(Qt::Horizontal, m_aac, this);
    m_volumeSlider = new AACSlider(Qt::Horizontal, m_aac, this);

    m_rateSlider->setRange(-40, 40);
    m_pitchSlider->setRange(-30, 30);
    m_volumeSlider->setRange(0, 100);

    //: How fast the voice speaks
    addNamed(layout, m_aac, tr("Rate"), m_rateSlider, true);
    //: How high or deep the voice is
    addNamed(layout, m_aac, tr("Pitch"), m_pitchSlider, true);
    addNamed(layout, m_aac, tr("Volume"), m_volumeSlider, true);

    //: A key that says something, to hear how the voice sounds
    m_previewButton       = new AACKeyButton(tr("Preview"), m_aac, this);
    m_previewSlowButton   = new AACKeyButton(tr("Preview slow"), m_aac, this);
    m_previewFastButton   = new AACKeyButton(tr("Preview fast"), m_aac, this);

    // Beside each other where there is room, see previewRows()
    for (AACKeyButton *key : {m_previewButton, m_previewSlowButton, m_previewFastButton})
        key->setProperty("aacSharesRow", true); // big words need the room
    m_speedsRow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_speedsRow->setProperty("aacTwoKeys", true); // see AACPagedArea
    m_speedsRow->setSpacing(8);
    m_speedsRow->addWidget(m_previewSlowButton, 1);
    m_speedsRow->addWidget(m_previewFastButton, 1);
    m_previewRow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_previewRow->setSpacing(8);
    m_previewRow->addWidget(m_previewButton, 1);
    m_previewRow->addLayout(m_speedsRow, 2);
    layout->addLayout(m_previewRow);

    connect(m_rateSlider,  SIGNAL(valueChanged(int)), this, SLOT(onSliderChanged()));
    connect(m_pitchSlider, SIGNAL(valueChanged(int)), this, SLOT(onSliderChanged()));
    connect(m_volumeSlider,SIGNAL(valueChanged(int)), this, SLOT(onSliderChanged()));

    connect(m_previewButton,       &AACKeyButton::keyActivated, this, &AACSpeechShapingBlock::onPreviewClicked);
    connect(m_previewSlowButton,   &AACKeyButton::keyActivated, this, &AACSpeechShapingBlock::onPreviewSpeedClicked);
    connect(m_previewFastButton,   &AACKeyButton::keyActivated, this, &AACSpeechShapingBlock::onPreviewSpeedClicked);
}

void AACSpeechShapingBlock::setRate(int v)   { m_rateSlider->setValue(v); }
void AACSpeechShapingBlock::setPitch(int v)  { m_pitchSlider->setValue(v); }
void AACSpeechShapingBlock::setVolume(int v) { m_volumeSlider->setValue(v); }

int AACSpeechShapingBlock::rate() const   { return m_rateSlider->value(); }
int AACSpeechShapingBlock::pitch() const  { return m_pitchSlider->value(); }
int AACSpeechShapingBlock::volume() const { return m_volumeSlider->value(); }

void AACSpeechShapingBlock::onSliderChanged()
{
    emit shapingChanged();
}

void AACSpeechShapingBlock::onPreviewClicked()
{
    emit previewRequested(0);
}

void AACSpeechShapingBlock::onPreviewSpeedClicked()
{
    emit previewRequested(sender() == m_previewSlowButton ? -1 : +1);
}

// ---------------- Typing Block ----------------

AACSpeechTypingBlock::AACSpeechTypingBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Typing behaviour"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_modeCombo = new AACComboBox(m_aac, this);
    //: Nothing is said while they type
    m_modeCombo->addItem(tr("Off"), AACSpeechConfig::SpeakNone);
    //: Each letter is said while they type it
    m_modeCombo->addItem(tr("Letters"), AACSpeechConfig::SpeakLetters);
    //: Each word is said when they have typed it
    m_modeCombo->addItem(tr("Words"), AACSpeechConfig::SpeakWords);
    //: Each sentence is said when they have typed it
    m_modeCombo->addItem(tr("Sentences"), AACSpeechConfig::SpeakPhrases);

    m_fatigueToggle = new AACToggle(m_aac, this);
    m_fatigueToggle->setText(tr("Fatigue mode"));
    nameControl(m_aac, m_fatigueToggle, m_fatigueToggle->text());

    addNamed(layout, m_aac, tr("Speak as you type"), m_modeCombo);
    layout->addWidget(m_fatigueToggle);

    connect(m_modeCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(onModeChanged(int)));
    connect(m_fatigueToggle, &AACToggle::toggled,
            this, &AACSpeechTypingBlock::onFatigueChanged);

    // The message bar can change this too
    setMode(m_aac->speakAsYouType());
    connect(m_aac, &AACAccessibilityManager::speakAsYouTypeChanged,
            this, &AACSpeechTypingBlock::setMode);
}

void AACSpeechTypingBlock::setMode(AACSpeechConfig::SpeakAsYouTypeMode mode)
{
    m_modeCombo->setCurrentIndex(m_modeCombo->findData(int(mode)));
}

AACSpeechConfig::SpeakAsYouTypeMode AACSpeechTypingBlock::mode() const
{
    return static_cast<AACSpeechConfig::SpeakAsYouTypeMode>(m_modeCombo->currentData().toInt());
}

void AACSpeechTypingBlock::setFatigueMode(bool on)
{
    m_fatigueToggle->setChecked(on);
}

bool AACSpeechTypingBlock::fatigueMode() const
{
    return m_fatigueToggle->isChecked();
}

void AACSpeechTypingBlock::onModeChanged(int)
{
    emit typingModeChanged(mode());
}

void AACSpeechTypingBlock::onFatigueChanged(bool on)
{
    emit fatigueModeChanged(on);
}

// ---------------- Pronunciation Block ----------------

AACSpeechPronunciationBlock::AACSpeechPronunciationBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Pronunciation overrides"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    auto *help = new QLabel(tr("Write a word, and then how it should sound."), this);
    help->setWordWrap(true);
    layout->addWidget(help);

    m_table = new QVBoxLayout();
    m_table->setContentsMargins(0, 0, 0, 0);
    m_table->setSpacing(8);
    layout->addLayout(m_table);
    addEntry();
}

void AACSpeechPronunciationBlock::addEntry(const QString &word, const QString &sound)
{
    Entry entry;
    entry.word = new AACTextField(m_aac, this);
    entry.sound = new AACTextField(m_aac, this);
    const int number = int(m_entries.size()) + 1;
    //: %1 is a number: the first word in the list, the second word, and so on
    addNamed(m_table, m_aac, tr("Word %1").arg(number), entry.word);
    //: %1 is a number: the first word in the list, the second word, and so on
    addNamed(m_table, m_aac, tr("How word %1 sounds").arg(number), entry.sound);
    entry.word->setText(word);
    entry.sound->setText(sound);
    connect(entry.word, &AACTextField::textEdited, this, &AACSpeechPronunciationBlock::keepOneEmpty);
    connect(entry.sound, &AACTextField::textEdited, this, &AACSpeechPronunciationBlock::keepOneEmpty);
    m_entries << entry;
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->controlsChanged();
}

void AACSpeechPronunciationBlock::keepOneEmpty()
{
    const Entry &last = m_entries.last();
    if (!last.word->text().isEmpty() || !last.sound->text().isEmpty())
        addEntry();
    emit entriesEdited();
}

void AACSpeechPronunciationBlock::setEntries(const QList<QPair<QString, QString>> &entries)
{
    while (QLayoutItem *row = m_table->takeAt(0)) {
        while (QLayoutItem *item = row->layout()->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        delete row;
    }
    m_entries.clear();
    for (const auto &entry : entries)
        addEntry(entry.first, entry.second);
    addEntry();
}

QList<QPair<QString, QString>> AACSpeechPronunciationBlock::entries() const
{
    QList<QPair<QString, QString>> out;
    for (const Entry &entry : m_entries) {
        const QString word = entry.word->text().trimmed();
        if (!word.isEmpty())
            out.append(qMakePair(word, entry.sound->text().trimmed()));
    }
    return out;
}

// ---------------- Phrases Block ----------------

AACSpeechPhrasesBlock::AACSpeechPhrasesBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Quick phrases"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_identityBtn        = new AACKeyButton(tr("My name is…"), m_aac, this);
    m_assistBtn          = new AACKeyButton(tr("I need assistance"), m_aac, this);
    m_waitBtn            = new AACKeyButton(tr("Please wait"), m_aac, this);
    m_emergencyHelpBtn   = new AACKeyButton(tr("I need help"), m_aac, this);
    m_emergencyDangerBtn = new AACKeyButton(tr("This is an emergency"), m_aac, this);

    layout->addWidget(m_identityBtn);
    layout->addWidget(m_assistBtn);
    layout->addWidget(m_waitBtn);
    layout->addWidget(m_emergencyHelpBtn);
    layout->addWidget(m_emergencyDangerBtn);

    connect(m_identityBtn,        &AACKeyButton::keyActivated, this, &AACSpeechPhrasesBlock::onIdentityPhraseClicked);
    connect(m_assistBtn,          &AACKeyButton::keyActivated, this, &AACSpeechPhrasesBlock::onAssistPhraseClicked);
    connect(m_waitBtn,            &AACKeyButton::keyActivated, this, &AACSpeechPhrasesBlock::onPleaseWaitPhraseClicked);
    connect(m_emergencyHelpBtn,   &AACKeyButton::keyActivated, this, &AACSpeechPhrasesBlock::onEmergencyHelpClicked);
    connect(m_emergencyDangerBtn, &AACKeyButton::keyActivated, this, &AACSpeechPhrasesBlock::onEmergencyDangerClicked);
}

void AACSpeechPhrasesBlock::onIdentityPhraseClicked()
{
    emit previewPhraseRequested(tr("My name is…"));
}

void AACSpeechPhrasesBlock::onAssistPhraseClicked()
{
    emit previewPhraseRequested(tr("I need assistance."));
}

void AACSpeechPhrasesBlock::onPleaseWaitPhraseClicked()
{
    emit previewPhraseRequested(tr("Please wait."));
}

void AACSpeechPhrasesBlock::onEmergencyHelpClicked()
{
    emit previewPhraseRequested(tr("I need help."));
}

void AACSpeechPhrasesBlock::onEmergencyDangerClicked()
{
    emit previewPhraseRequested(tr("This is an emergency."));
}

// ---------------- History + Recovery Block ----------------

AACSpeechHistoryRecoveryBlock::AACSpeechHistoryRecoveryBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("History & recovery"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_historyCombo = new AACComboBox(m_aac, this);
    m_lockToggle   = new AACToggle(m_aac, this);
    m_lockToggle->setText(tr("Lock voice identity"));
    nameControl(m_aac, m_lockToggle, m_lockToggle->text());
    m_lockTimerCombo = new AACComboBox(m_aac, this);
    //: Never. The other choices are a number of minutes.
    m_lockTimerCombo->addItem(tr("No timer"), 0);
    m_lockTimerCombo->addItem(tr("5 minutes"), 5);
    m_lockTimerCombo->addItem(tr("15 minutes"), 15);
    m_lockTimerCombo->addItem(tr("30 minutes"), 30);
    m_lockTimerCombo->addItem(tr("60 minutes"), 60);

    //: Goes back to the voice they used before
    m_recoverButton = new AACKeyButton(tr("Recover voice"), m_aac, this);

    m_historyCombo->setWordWrap(true);
    addNamed(layout, m_aac, tr("Voices used before"), m_historyCombo);
    layout->addWidget(m_lockToggle);
    addNamed(layout, m_aac, tr("Lock timer"), m_lockTimerCombo);
    layout->addWidget(m_recoverButton);

    connect(m_historyCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(onHistoryChanged(int)));
    connect(m_lockToggle, &AACToggle::toggled,
            this, &AACSpeechHistoryRecoveryBlock::onLockChanged);
    connect(m_lockTimerCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(onLockTimerChanged(int)));
    connect(m_recoverButton, &AACKeyButton::keyActivated,
            this, &AACSpeechHistoryRecoveryBlock::onRecoverClicked);
}

void AACSpeechHistoryRecoveryBlock::setHistory(const QStringList &items)
{
    m_historyCombo->clear();
    m_historyCombo->addItems(items);
}

void AACSpeechHistoryRecoveryBlock::setLockEnabled(bool locked)
{
    m_lockToggle->setChecked(locked);
}

bool AACSpeechHistoryRecoveryBlock::lockEnabled() const
{
    return m_lockToggle->isChecked();
}

void AACSpeechHistoryRecoveryBlock::setLockTimerMinutes(int minutes)
{
    for (int i = 0; i < m_lockTimerCombo->count(); ++i) {
        if (m_lockTimerCombo->itemData(i).toInt() == minutes) {
            m_lockTimerCombo->setCurrentIndex(i);
            return;
        }
    }
}

int AACSpeechHistoryRecoveryBlock::lockTimerMinutes() const
{
    return m_lockTimerCombo->currentData().toInt();
}

void AACSpeechHistoryRecoveryBlock::onHistoryChanged(int index)
{
    if (index >= 0)
        emit historyItemSelected(index);
}

void AACSpeechHistoryRecoveryBlock::onLockChanged(bool on)
{
    emit lockChanged(on);
}

void AACSpeechHistoryRecoveryBlock::onLockTimerChanged(int index)
{
    emit lockTimerChanged(m_lockTimerCombo->itemData(index).toInt());
}

void AACSpeechHistoryRecoveryBlock::onRecoverClicked()
{
    emit recoveryRequested();
}

// ---------------- Export Block ----------------

AACSpeechExportBlock::AACSpeechExportBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Export / import"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_exportButton   = new AACKeyButton(tr("Export JSON profile"), m_aac, this);
    m_importButton   = new AACKeyButton(tr("Import JSON profile"), m_aac, this);
    m_snapshotButton = new AACKeyButton(tr("Copy snapshot to clipboard"), m_aac, this);
    m_qrButton       = new AACKeyButton(tr("Copy QR payload text"), m_aac, this);

    layout->addWidget(m_exportButton);
    layout->addWidget(m_importButton);
    layout->addWidget(m_snapshotButton);
    layout->addWidget(m_qrButton);

    connect(m_exportButton,   &AACKeyButton::keyActivated, this, &AACSpeechExportBlock::onExportClicked);
    connect(m_importButton,   &AACKeyButton::keyActivated, this, &AACSpeechExportBlock::onImportClicked);
    connect(m_snapshotButton, &AACKeyButton::keyActivated, this, &AACSpeechExportBlock::onSnapshotClicked);
    connect(m_qrButton,       &AACKeyButton::keyActivated, this, &AACSpeechExportBlock::onQrClicked);
}

void AACSpeechExportBlock::onExportClicked()
{
    emit exportRequested();
}

void AACSpeechExportBlock::onImportClicked()
{
    emit importRequested();
}

void AACSpeechExportBlock::onSnapshotClicked()
{
    emit snapshotRequested();
}

void AACSpeechExportBlock::onQrClicked()
{
    emit qrRequested();
}

// ---------------- Analytics Block ----------------

AACSpeechAnalyticsBlock::AACSpeechAnalyticsBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Local analytics"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    auto *form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(4);

    m_presetLabel = new QLabel("-", this);
    m_voiceLabel  = new QLabel("-", this);
    m_rateLabel   = new QLabel("-", this);
    m_pitchLabel  = new QLabel("-", this);
    m_volumeLabel = new QLabel("-", this);

    form->addRow(tr("Most used preset:"), m_presetLabel);
    form->addRow(tr("Most used voice:"),  m_voiceLabel);
    form->addRow(tr("Average rate:"),     m_rateLabel);
    form->addRow(tr("Average pitch:"),    m_pitchLabel);
    form->addRow(tr("Average volume:"),   m_volumeLabel);
    form->setProperty("aacAboveWhenNarrow", true); // see AACPagedArea

    layout->addLayout(form);
}

QStringList AACSpeechAnalyticsBlock::details() const
{
    return shownIn(this);
}

void AACSpeechAnalyticsBlock::setMostUsedPreset(const QString &name)
{
    m_presetLabel->setText(name.isEmpty() ? "-" : name);
}

void AACSpeechAnalyticsBlock::setMostUsedVoice(const QString &name)
{
    m_voiceLabel->setText(name.isEmpty() ? "-" : name);
}

void AACSpeechAnalyticsBlock::setAverageRate(int v)
{
    m_rateLabel->setText(QString::number(v));
}

void AACSpeechAnalyticsBlock::setAveragePitch(int v)
{
    m_pitchLabel->setText(QString::number(v));
}

void AACSpeechAnalyticsBlock::setAverageVolume(int v)
{
    m_volumeLabel->setText(QString::number(v));
}

// ---------------- Reset Block ----------------

AACSpeechResetBlock::AACSpeechResetBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Reset"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    //: Speech settings go back to how they began, and people keep the voice they can use
    m_resetButton = new AACKeyButton(tr("AAC-safe reset"), m_aac, this);
    m_resetButton->setAccessibleDescription(
        tr("Puts the speech settings back to normal and clears your pronunciations. Your voice stays the same."));
    layout->addWidget(m_resetButton);

    connect(m_resetButton, &AACKeyButton::keyActivated,
            this, &AACSpeechResetBlock::onResetClicked);

    m_putBackButton = new AACKeyButton(tr("Put it back"), m_aac, this);
    nameControl(m_aac, m_putBackButton, m_putBackButton->text());
    m_putBackButton->setAccessibleDescription(
        tr("Brings back your speech settings and pronunciations from before the reset."));
    m_putBackButton->hide();
    layout->addWidget(m_putBackButton);
    connect(m_putBackButton, &AACKeyButton::keyActivated,
            this, &AACSpeechResetBlock::putBackRequested);
}

void AACSpeechResetBlock::showPutBack(bool show)
{
    m_putBackButton->setVisible(show);
}

void AACSpeechResetBlock::onResetClicked()
{
    emit resetRequested();
}

// ---------------- Status Block ----------------

AACSpeechStatusBlock::AACSpeechStatusBlock(AACAccessibilityManager *aac, QWidget *parent)
    : QWidget(parent)
    , m_aac(aac)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *title = new QLabel(tr("Speech engine status"), this);
    title->setProperty("aacBlockTitle", true);
    layout->addWidget(title);

    m_statusLabel = new QLabel("-", this);
    m_detailLabel = new QLabel("-", this);
    m_detailLabel->setWordWrap(true);

    layout->addWidget(m_statusLabel);
    layout->addWidget(m_detailLabel);
}

QStringList AACSpeechStatusBlock::details() const
{
    QStringList out;
    for (const QLabel *label : {m_statusLabel, m_detailLabel})
        if (!label->text().isEmpty() && label->text() != QLatin1String("-"))
            out << label->text();
    return out;
}

void AACSpeechStatusBlock::setStatusText(const QString &text)
{
    m_statusLabel->setText(text);
}

void AACSpeechStatusBlock::setDetailText(const QString &text)
{
    m_detailLabel->setText(text);
}

// ============================================================
// Helper classes (AACVoiceResolver, AACPresetEngine, AACSpeechSafety)
// ============================================================

void AACVoiceResolver::setVoices(const QList<AACVoice> &voices)
{
    m_voiceInfos.clear();
    for (const AACVoice &v : voices) {
        VoiceInfo info;
        info.voice = v;
        // In words, because this is also said aloud
        QStringList parts;
        parts << v.name;
        if (const QString language = AACTranslations::voiceLanguage(v.locale); !language.isEmpty())
            parts << language;
        if (!v.details.isEmpty())
            parts << v.details;
        info.label = parts.join(", ");
        m_voiceInfos.push_back(info);
    }
}

int AACVoiceResolver::findByNameFragment(const QString &fragment) const
{
    if (fragment.isEmpty())
        return -1;
    const QString f = fragment.toLower();
    for (int i = 0; i < m_voiceInfos.size(); ++i) {
        if (m_voiceInfos[i].voice.name.toLower().contains(f))
            return i;
    }
    return -1;
}

int AACVoiceResolver::findByName(const QString &name, const QString &locale) const
{
    int found = -1;
    for (int i = 0; i < m_voiceInfos.size(); ++i) {
        if (m_voiceInfos[i].voice.name != name)
            continue;
        if (m_voiceInfos[i].voice.locale.name() == locale)
            return i;
        if (found < 0)
            found = i;
    }
    return found;
}

int AACVoiceResolver::findClosestByLocaleHint(QLocale::Language lang,
                                              QLocale::Country country) const
{
    int best = -1;
    for (int i = 0; i < m_voiceInfos.size(); ++i) {
        const QLocale loc = m_voiceInfos[i].voice.locale;
        if (loc.language() == lang) {
            if (country == QLocale::AnyCountry || loc.country() == country)
                return i;
            if (best < 0)
                best = i;
        }
    }
    return best;
}

namespace {
// Full volume is normal. Only a preset that is meant to be softer has less.
static const AACPresetEngine::Preset kPresets[] = {
    //: A voice with nothing changed: normal speed, height and loudness
    { "identity_neutral", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Neutral identity"), "", 0, 0, 100, "identity",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Balanced rate and pitch for everyday use.") },
    { "identity_calm", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Calm / soft"), "", -10, -5, 70, "identity",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Softer, slightly slower voice for low-fatigue use.") },
    { "identity_bright", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Bright / clear"), "", 10, 5, 100, "identity",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Slightly faster and brighter for clearer articulation.") },
    { "regional_uk", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Regional: UK English"), "UK", 0, 0, 100, "regional",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Prefers UK English voices when available.") },
    { "regional_us", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Regional: US English"), "US", 0, 0, 100, "regional",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Prefers US English voices when available.") },
    { "style_reading", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Style: Reading"), "", -5, -2, 100, "style",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Slightly slower for reading longer text.") },
    { "style_announcement", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Style: Announcement"), "", 15, 5, 100, "style",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Faster and at full volume for short announcements.") },
    { "fatigue_low", QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Fatigue: Low effort"), "", -15, -5, 75, "fatigue",
      QT_TRANSLATE_NOOP("AACSpeechSettingsScreen", "Lower rate and pitch to reduce listening effort.") }
};
}

AACPresetEngine::AACPresetEngine()
{
    m_presets = kPresets;
    m_presetCount = int(sizeof(kPresets) / sizeof(kPresets[0]));
}

int AACPresetEngine::indexForId(const QString &id) const
{
    for (int i = 0; i < m_presetCount; ++i) {
        if (id == m_presets[i].id)
            return i;
    }
    return -1;
}

double AACPresetEngine::mapRateToTts(int rate)
{
    return rate / 40.0; // 0 is the voice's normal speed. See aacSpeechSpeed.
}

double AACPresetEngine::mapPitchToTts(int pitch)
{
    return (pitch / 30.0) * 0.3; // 0 is the voice's normal pitch
}

double AACPresetEngine::mapVolumeToTts(int volume)
{
    return qBound(0.0, volume / 100.0, 1.0);
}

QString AACSpeechSafety::statusForState(AACSpeechOutput::State state,
                                        bool hasVoices) const
{
    if (!hasVoices)
        return AACSpeechSettingsScreen::tr("No voices available");
    switch (state) {
    //: The voice can speak, and is not speaking now
    case AACSpeechOutput::Ready:    return AACSpeechSettingsScreen::tr("Ready");
    case AACSpeechOutput::Synthesizing:
    case AACSpeechOutput::Speaking: return AACSpeechSettingsScreen::tr("Speaking");
    //: The voice does not work
    case AACSpeechOutput::Error:    return AACSpeechSettingsScreen::tr("Error");
    default:                      return AACSpeechSettingsScreen::tr("Unknown");
    }
}

QString AACSpeechSafety::noVoicesDetail() const
{
    return AACSpeechSettingsScreen::tr("No text-to-speech voices were found. "
        "Check your operating system speech settings.");
}

QString AACSpeechSafety::engineErrorDetail() const
{
    return AACSpeechSettingsScreen::tr("The speech engine reported an error. "
        "Try another voice or check system speech settings.");
}

// ============================================================
// AACSpeechSettingsScreen
// ============================================================

AACSpeechSettingsScreen::AACSpeechSettingsScreen(AACAccessibilityManager *aac, QWidget *parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Speech settings"));

    // Moves by screenfuls when a section does not fit the display
    m_area = new AACPagedArea(m_aac, this);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_area);
    m_rootLayout = m_area->column();

    // Saved as soon as something changes, so that nobody loses their voice when a battery runs
    // out. Several changes in a row, like moving a slider, are written together.
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(250);
    connect(&m_saveTimer, &QTimer::timeout, this, &AACSpeechSettingsScreen::saveSettings);

    setupUi();
    reloadVoices();
    loadSettings();
    connectSignals();
    useForSpeaking();
    updateIdentityBlock();
    updateStatusBlock();
    updateAnalyticsBlock();
    updateHistoryBlock();
    m_saveTimer.stop(); // showing what was saved is not a change
}

AACSpeechSettingsScreen::~AACSpeechSettingsScreen()
{
    saveSettings();
}

void AACSpeechSettingsScreen::setProfileId(const QString &profileId)
{
    if (m_profileId == profileId)
        return;
    saveSettings();
    m_profileId = profileId;
    loadSettings();
    useForSpeaking();
    updateIdentityBlock();
    updateAnalyticsBlock();
    updateHistoryBlock();
    m_saveTimer.stop(); // showing what was saved is not a change
}

bool AACSpeechSettingsScreen::fatigueMode() const
{
    return m_typingBlock->fatigueMode();
}

// AACScreenAdapter overrides

QList<QWidget*> AACSpeechSettingsScreen::interactiveWidgets() const
{
    // Only the open section, so nothing in the others is scaled, scanned or reached.
    // Asked for each time, because the pronunciation table grows.
    QList<QWidget*> out;
    if (m_section == 0) {
        for (const Section &section : m_sections)
            if (section.opener)
                out << section.opener;
    } else {
        for (QWidget *block : m_sections.at(m_section).blocks)
            out += AACFocusManager::controlsIn(block);
    }
    return out << m_back;
}

QList<QWidget*> AACSpeechSettingsScreen::primaryWidgets() const
{
    return interactiveWidgets();
}

QLayout* AACSpeechSettingsScreen::rootLayout() const
{
    return m_rootLayout;
}

void AACSpeechSettingsScreen::setupUi()
{
    m_identityBlock      = new AACSpeechIdentityBlock(m_aac, this);
    m_presetsBlock       = new AACSpeechPresetsBlock(m_aac, this);
    m_voiceBlock         = new AACSpeechVoiceBlock(m_aac, this);
    m_outputBlock        = new AACSpeechOutputBlock(m_aac, this);
    m_shapingBlock       = new AACSpeechShapingBlock(m_aac, this);
    m_typingBlock        = new AACSpeechTypingBlock(m_aac, this);
    m_pronunciationBlock = new AACSpeechPronunciationBlock(m_aac, this);
    m_phrasesBlock       = new AACSpeechPhrasesBlock(m_aac, this);
    m_historyBlock       = new AACSpeechHistoryRecoveryBlock(m_aac, this);
    m_exportBlock        = new AACSpeechExportBlock(m_aac, this);
    m_analyticsBlock     = new AACSpeechAnalyticsBlock(m_aac, this);
    m_resetBlock         = new AACSpeechResetBlock(m_aac, this);
    m_statusBlock        = new AACSpeechStatusBlock(m_aac, this);

    // The first is the list itself
    m_sections.append({tr("Speech settings"), tr("Choose what to change."), {}, nullptr});
    addSection(tr("Voice and output"), tr("Your voice, and where you hear it."),
               {m_voiceBlock, m_outputBlock});
    addSection(tr("Speed, pitch and volume"), tr("How your voice sounds. Press Preview to hear it."),
               {m_presetsBlock, m_shapingBlock});
    addSection(tr("Typing"), tr("What is said while you type, and Fatigue mode."), {m_typingBlock});
    addSection(tr("Pronunciation"), tr("Write how words should sound."), {m_pronunciationBlock});
    addSection(tr("Quick phrases"), tr("Each key says its phrase aloud."), {m_phrasesBlock});
    addSection(tr("About your voice"), tr("Details of your voice, and your notes about it."),
               {m_identityBlock, m_analyticsBlock, m_statusBlock});
    addSection(tr("Earlier voices"), tr("Go back to a voice you used before, or lock the one you have."),
               {m_historyBlock});
    addSection(tr("Save and reset"), tr("Save your speech settings in a file, get them back, or put them back to normal."),
               {m_exportBlock, m_resetBlock});
    for (QBoxLayout *row : m_shapingBlock->previewRows())
        m_area->arrangeRow(row, AACPagedArea::LongestWord);
    // Two keys beside each other where there is room
    for (int i = 1; i + 1 < m_sections.size(); i += 2)
        m_area->addRow({m_sections.at(i).opener, m_sections.at(i + 1).opener}, -1, AACPagedArea::LongestWord);
    for (const Section &section : std::as_const(m_sections)) {
        for (QWidget *block : section.blocks) {
            m_rootLayout->addWidget(block);
            block->hide();
        }
    }

    m_presetsBlock->populatePresets(m_presetEngine);

    // Last, so leaving is always in the same place
    m_back = new AACKeyButton(tr("Back"), m_aac, this);
    m_rootLayout->addWidget(m_back);
    connect(m_back, &AACKeyButton::keyActivated, this, [this]() {
        if (m_section != 0 && m_aac->earcons())
            m_aac->earcons()->navBack(); // leaving the screen has its own
        goBack();
    });

    // Headings go onto more lines on a narrow display
    for (QLabel *label : findChildren<QLabel*>())
        label->setWordWrap(true);

    for (QWidget *control : AACFocusManager::controlsIn(m_rootLayout->parentWidget()))
        if (auto *key = qobject_cast<AACKeyButton*>(control))
            nameControl(m_aac, key, key->text());
}

void AACSpeechSettingsScreen::addSection(const QString &name, const QString &help, const QList<QWidget*> &blocks)
{
    const int number = int(m_sections.size());
    auto *opener = new AACKeyButton(name, m_aac, this);
    opener->setObjectName(QStringLiteral("speechSection%1").arg(number));
    opener->setAccessibleDescription(help);
    connect(opener, &AACKeyButton::keyActivated, this, [this, number]() {
        if (m_aac->earcons())
            m_aac->earcons()->navForward();
        openSection(number);
    });
    m_sections.append({name, help, blocks, opener});
}

void AACSpeechSettingsScreen::showList()
{
    if (m_section != 0)
        openSection(0);
}

bool AACSpeechSettingsScreen::goBack()
{
    if (m_section != 0)
        openSection(0);
    else
        emit backRequested();
    return true;
}

void AACSpeechSettingsScreen::openSection(int section)
{
    const int from = m_section;
    m_section = section;
    for (int i = 0; i < m_sections.size(); ++i) {
        if (m_sections.at(i).opener)
            m_sections.at(i).opener->setVisible(section == 0);
        for (QWidget *block : std::as_const(m_sections.at(i).blocks))
            block->setVisible(i == section);
    }
    setScreenTitle(m_sections.at(section).name);

    AACFocusManager *focus = m_aac->focusManager();
    if (!isVisible()) {
        focus->forgetScreen(this);
        return;
    }
    const QList<QWidget*> controls = interactiveWidgets();
    for (QWidget *control : controls)
        control->installEventFilter(this); // for dwell
    m_aac->layoutEngine()->applyLayout(this);
    m_area->arrange();
    m_area->showPart(0);
    emitInitialTitle();
    if (section != 0) // on the way back, the key they are on again is enough
        m_aac->speechEngine()->speakNotification(m_title, SpeechPriority::System);
    focus->focusOn(section != 0 ? controls.first() : m_sections.at(from).opener);
}

// The answer to something they asked, so a message does not hold it up
void AACSpeechSettingsScreen::sayVoiceDetails()
{
    const QStringList details = m_identityBlock->details() + m_statusBlock->details() + m_analyticsBlock->details();
    m_aac->speechEngine()->speakAsked(details.join(QStringLiteral(". ")));
}

QString AACSpeechSettingsScreen::screenLevelHelp() const
{
    const Section &open = m_sections.at(m_section);
    //: %1 is a group of settings, %2 is a sentence about it
    return tr("%1. %2").arg(open.name, open.help);
}

QString AACSpeechSettingsScreen::contextualHelpForElement(const QString &id) const
{
    for (const Section &section : m_sections)
        if (section.opener && section.opener->objectName() == id)
            return section.help;
    return QString();
}

QString AACSpeechSettingsScreen::contextualHelp() const
{
    const Section &open = m_sections.at(m_section);
    if (m_section != 0)
        //: %1 is a group of settings, %2 is a sentence about it
        return tr("%1. %2 Changes are kept straight away. "
                  "Press Escape to go back to Speech Settings.").arg(open.name, open.help);
    return tr("Speech Settings. "
               "Each key opens its own settings. "
               "Changes are kept straight away. "
               "Press F1 for AAC Settings. "
               "Press F3 for App Settings. "
               "Press Escape to go back.");
}
void AACSpeechSettingsScreen::connectSignals()
{
    connect(m_aac->speechEngine(), &AACSpeechEngine::stateChanged,
            this, &AACSpeechSettingsScreen::onTtsStateChanged);
    connect(m_identityBlock, &AACSpeechIdentityBlock::notesEdited,
            this, &AACSpeechSettingsScreen::saveSoon);
    connect(m_identityBlock, &AACSpeechIdentityBlock::sayDetailsRequested,
            this, &AACSpeechSettingsScreen::sayVoiceDetails);
    connect(m_presetsBlock, &AACSpeechPresetsBlock::presetChanged,
            this, &AACSpeechSettingsScreen::onPresetChanged);
    connect(m_voiceBlock, &AACSpeechVoiceBlock::voiceChanged,
            this, &AACSpeechSettingsScreen::onVoiceChanged);
    connect(m_voiceBlock, &AACSpeechVoiceBlock::recheckRequested,
            this, [this]() {
        reloadVoices();
        restoreVoice();
        useForSpeaking();
        updateIdentityBlock();
        updateStatusBlock();
    });
    connect(m_outputBlock, &AACSpeechOutputBlock::deviceChosen,
            this, &AACSpeechSettingsScreen::useForSpeaking);
    connect(m_shapingBlock, &AACSpeechShapingBlock::shapingChanged,
            this, &AACSpeechSettingsScreen::onShapingChanged);
    connect(m_shapingBlock, &AACSpeechShapingBlock::previewRequested,
            this, &AACSpeechSettingsScreen::onPreviewRequested);
    connect(m_pronunciationBlock, &AACSpeechPronunciationBlock::entriesEdited,
            this, &AACSpeechSettingsScreen::useForSpeaking);
    connect(m_typingBlock, &AACSpeechTypingBlock::typingModeChanged,
            this, &AACSpeechSettingsScreen::onTypingModeChanged);
    connect(m_typingBlock, &AACSpeechTypingBlock::fatigueModeChanged,
            this, &AACSpeechSettingsScreen::onFatigueModeChanged);
    connect(m_phrasesBlock, &AACSpeechPhrasesBlock::previewPhraseRequested,
            this, &AACSpeechSettingsScreen::onPhrasePreviewRequested);
    connect(m_historyBlock, &AACSpeechHistoryRecoveryBlock::historyItemSelected,
            this, &AACSpeechSettingsScreen::onHistoryItemSelected);
    connect(m_historyBlock, &AACSpeechHistoryRecoveryBlock::lockChanged,
            this, &AACSpeechSettingsScreen::onLockChanged);
    connect(m_historyBlock, &AACSpeechHistoryRecoveryBlock::lockTimerChanged,
            this, &AACSpeechSettingsScreen::onLockTimerChanged);
    connect(m_historyBlock, &AACSpeechHistoryRecoveryBlock::recoveryRequested,
            this, &AACSpeechSettingsScreen::onRecoveryRequested);
    connect(m_exportBlock, &AACSpeechExportBlock::exportRequested,
            this, &AACSpeechSettingsScreen::onExportRequested);
    connect(m_exportBlock, &AACSpeechExportBlock::importRequested,
            this, &AACSpeechSettingsScreen::onImportRequested);
    connect(m_exportBlock, &AACSpeechExportBlock::snapshotRequested,
            this, &AACSpeechSettingsScreen::onSnapshotRequested);
    connect(m_exportBlock, &AACSpeechExportBlock::qrRequested,
            this, &AACSpeechSettingsScreen::onQrRequested);
    connect(m_resetBlock, &AACSpeechResetBlock::resetRequested,
            this, &AACSpeechSettingsScreen::onResetRequested);
    connect(m_resetBlock, &AACSpeechResetBlock::putBackRequested,
            this, &AACSpeechSettingsScreen::onPutBackRequested);
connect(m_typingBlock, &AACSpeechTypingBlock::fatigueModeChanged,
        m_aac, &AACAccessibilityManager::setFatigueMode);
}

void AACSpeechSettingsScreen::reloadVoices()
{
    const QList<AACVoice> voices = m_aac->speechEngine()->voices();
    const QSignalBlocker quiet(m_voiceBlock); // filling the list is not choosing a voice
    m_voiceResolver.setVoices(voices);
    m_hasVoices = m_voiceResolver.hasVoices();
    m_voiceBlock->setVoices(m_voiceResolver.voiceInfos());
    m_voiceBlock->setHasVoices(m_hasVoices);
    m_voiceBlock->setStabilityInfo(voices.size(),
                                   m_lastVoiceChange.isValid()
                                       ? QLocale().toString(m_lastVoiceChange, QLocale::ShortFormat)
                                       : tr("Unknown"));
}

void AACSpeechSettingsScreen::updateIdentityBlock()
{
    if (!m_hasVoices || m_lastVoiceIndex < 0
        || m_lastVoiceIndex >= m_voiceResolver.voiceInfos().size())
        return;

    const auto &info = m_voiceResolver.voiceInfos().at(m_lastVoiceIndex);
    const QString language = AACTranslations::voiceLanguage(info.voice.locale);

    m_identityBlock->setCurrentVoiceInfo(info.voice.name,
                                         language.isEmpty() ? QStringLiteral("-") : language,
                                         info.voice.system,
                                         QStringLiteral("-"));
}

void AACSpeechSettingsScreen::updateVoiceBlock()
{
    m_voiceBlock->setHasVoices(m_hasVoices);
}

void AACSpeechSettingsScreen::updateStatusBlock()
{
    const auto state = m_aac->speechEngine()->state();
    const QString status = m_safety.statusForState(state, m_hasVoices);
    m_statusBlock->setStatusText(status);

    if (!m_hasVoices)
        m_statusBlock->setDetailText(m_safety.noVoicesDetail());
    else if (state == AACSpeechOutput::Error)
        m_statusBlock->setDetailText(m_safety.engineErrorDetail());
    else
        m_statusBlock->setDetailText(QString());
}

void AACSpeechSettingsScreen::updateAnalyticsBlock()
{
    QString bestPreset;
    int bestPresetCount = 0;
    for (auto it = m_presetUsage.cbegin(); it != m_presetUsage.cend(); ++it) {
        if (it.value() > bestPresetCount) {
            bestPresetCount = it.value();
            bestPreset = it.key();
        }
    }

    QString bestVoice;
    int bestVoiceCount = 0;
    for (auto it = m_voiceUsage.cbegin(); it != m_voiceUsage.cend(); ++it) {
        if (it.value() > bestVoiceCount) {
            bestVoiceCount = it.value();
            bestVoice = it.key();
        }
    }

    int avgRate   = (m_shapingSamples > 0) ? m_rateSum   / m_shapingSamples : 0;
    int avgPitch  = (m_shapingSamples > 0) ? m_pitchSum  / m_shapingSamples : 0;
    int avgVolume = (m_shapingSamples > 0) ? m_volumeSum / m_shapingSamples : 0;

    const int preset = m_presetEngine.indexForId(bestPreset);
    m_analyticsBlock->setMostUsedPreset(preset < 0 ? QString() : tr(m_presetEngine.presetAt(preset).label));
    m_analyticsBlock->setMostUsedVoice(bestVoice);
    m_analyticsBlock->setAverageRate(avgRate);
    m_analyticsBlock->setAveragePitch(avgPitch);
    m_analyticsBlock->setAverageVolume(avgVolume);
}

void AACSpeechSettingsScreen::updateHistoryBlock()
{
    const QSignalBlocker quiet(m_historyBlock); // showing the voices used before must not go back to one
    m_historyBlock->setHistory(m_voiceHistory);
    m_historyBlock->setLockEnabled(m_lockEnabled);
    m_historyBlock->setLockTimerMinutes(m_lockMinutes);
    m_voiceBlock->setLocked(m_lockEnabled);
}

// ------------------------------------------------------------
// Behaviour
// ------------------------------------------------------------

void AACSpeechSettingsScreen::applyPreset(int index)
{
    if (index < 0 || index >= m_presetEngine.presetCount())
        return;

    const auto &preset = m_presetEngine.presetAt(index);
    const int voiceIndex = resolveVoiceIndexForPreset(preset);
    chooseVoice(voiceIndex);

    m_shapingBlock->setRate(preset.rate);
    m_shapingBlock->setPitch(preset.pitch);
    m_shapingBlock->setVolume(preset.volume);

    applyCurrentShapingToTts();
    recordVoiceUsage(QString::fromLatin1(preset.id),
                     voiceIndex >= 0 ? m_voiceResolver.voiceInfos().at(voiceIndex).voice.name
                                     : QString());
}

// Everything the app says uses what is chosen here
void AACSpeechSettingsScreen::useForSpeaking()
{
    AACSpeechConfig cfg = m_aac->speechConfig(); // the rest of it is chosen elsewhere
    if (m_lastVoiceIndex >= 0 && m_lastVoiceIndex < m_voiceResolver.voiceInfos().size()) {
        const AACVoice voice = m_voiceResolver.voiceInfos().at(m_lastVoiceIndex).voice;
        cfg.voiceName = voice.name;
        cfg.language  = voice.locale.name();
    }
    cfg.rate      = AACPresetEngine::mapRateToTts(m_shapingBlock->rate());
    cfg.pitch     = AACPresetEngine::mapPitchToTts(m_shapingBlock->pitch());
    cfg.volume    = AACPresetEngine::mapVolumeToTts(m_shapingBlock->volume());
    cfg.outputDevice = m_outputBlock->device();
    cfg.pronunciations = m_pronunciationBlock->entries();
    m_aac->setSpeechConfig(cfg);
    saveSoon();
}

void AACSpeechSettingsScreen::applyCurrentShapingToTts()
{
    useForSpeaking();
    recordShapingSample(m_shapingBlock->rate(),
                        m_shapingBlock->pitch(),
                        m_shapingBlock->volume());
}

void AACSpeechSettingsScreen::applyVoiceByIndex(int index)
{
    if (index < 0 || index >= m_voiceResolver.voiceInfos().size())
        return;

    const auto &info = m_voiceResolver.voiceInfos().at(index);
    m_lastVoiceIndex = index;
    m_voiceName = info.voice.name;
    m_voiceLocale = info.voice.locale.name();
    m_lastVoiceChange = QDateTime::currentDateTime();
    rememberCurrentVoiceIndex();
    updateIdentityBlock();
    updateVoiceBlock();
    useForSpeaking();
}

// From a preset, the voices used before or a file. A locked voice stays.
void AACSpeechSettingsScreen::chooseVoice(int index)
{
    if (index < 0 || m_lockEnabled)
        return;
    const QSignalBlocker quiet(m_voiceBlock);
    m_voiceBlock->setCurrentVoiceIndex(index);
    applyVoiceByIndex(index);
}

// The chosen voice, or the computer's own while there is none or it is not on this device
void AACSpeechSettingsScreen::restoreVoice()
{
    const int chosen = m_voiceName.isEmpty() ? -1 : m_voiceResolver.findByName(m_voiceName, m_voiceLocale);
    const AACVoice own = m_aac->speechEngine()->defaultVoice();
    const int index = chosen >= 0 ? chosen : m_voiceResolver.findByName(own.name, own.locale.name());

    m_lastVoiceIndex = index;

    const QSignalBlocker quiet(m_voiceBlock);
    m_voiceBlock->setCurrentVoiceIndex(index);
    if (m_hasVoices)
        m_voiceBlock->setSafeMode(!m_voiceName.isEmpty() && chosen < 0,
                                  //: %1 is the name of a voice
                                  tr("%1 is not on this device, so another voice is used.").arg(m_voiceName));
}

int AACSpeechSettingsScreen::resolveVoiceIndexForPreset(const AACPresetEngine::Preset &preset) const
{
    // The voice is who somebody is, so it stays unless the preset asks for a country, there is
    // a voice from there, and theirs is from somewhere else
    const QString country = QString::fromLatin1(preset.preferredVoiceName);
    if (country.isEmpty())
        return -1;
    const QLocale::Country wanted = country == QLatin1String("UK") ? QLocale::UnitedKingdom : QLocale::UnitedStates;
    const auto fits = [this, wanted](int index) {
        if (index < 0 || index >= m_voiceResolver.voiceInfos().size())
            return false;
        const QLocale locale = m_voiceResolver.voiceInfos().at(index).voice.locale;
        return locale.language() == QLocale::English && locale.country() == wanted;
    };
    if (fits(m_lastVoiceIndex))
        return -1;
    const int closest = m_voiceResolver.findClosestByLocaleHint(QLocale::English, wanted);
    return fits(closest) ? closest : -1;
}

void AACSpeechSettingsScreen::rememberCurrentVoiceIndex()
{
    if (m_lastVoiceIndex < 0 || m_lastVoiceIndex >= m_voiceResolver.voiceInfos().size())
        return;

    const QString name = m_voiceResolver.voiceInfos().at(m_lastVoiceIndex).voice.name;
    if (!name.isEmpty() && !m_voiceHistory.contains(name)) {
        m_voiceHistory.prepend(name);
        while (m_voiceHistory.size() > 10)
            m_voiceHistory.removeLast();
    }
}

void AACSpeechSettingsScreen::loadSettings()
{
    QSettings s(settingsPathForProfile(m_profileId), QSettings::IniFormat);

    const QSignalBlocker quiet(m_presetsBlock); // showing the preset must not use it again
    const QSignalBlocker alsoQuiet(m_shapingBlock);
    const int presetIndex = s.value("presetIndex", 0).toInt();
    m_presetsBlock->setCurrentPresetIndex(presetIndex);

    const int rate   = s.value("rate", 0).toInt();
    const int pitch  = s.value("pitch", 0).toInt();
    const int volume = s.value("volume", 100).toInt();
    m_shapingBlock->setRate(rate);
    m_shapingBlock->setPitch(pitch);
    m_shapingBlock->setVolume(volume);

    // Older settings only have the voice's place in the list, which changes with the voices
    m_voiceName = s.value("voiceName").toString();
    m_voiceLocale = s.value("voiceLocale").toString();
    const int voiceIndex = s.value("voiceIndex", -1).toInt();
    if (!s.contains("voiceName") && voiceIndex >= 0 && voiceIndex < m_voiceResolver.voiceInfos().size()) {
        const AACVoice voice = m_voiceResolver.voiceInfos().at(voiceIndex).voice;
        m_voiceName = voice.name;
        m_voiceLocale = voice.locale.name();
    }
    restoreVoice();
    m_outputBlock->setDevice(s.value("outputDevice").toString(), s.value("outputDeviceName").toString());

    const bool fatigue = s.value("fatigueMode", false).toBool();
    m_typingBlock->setFatigueMode(fatigue);

    QList<QPair<QString, QString>> pronunciations;
    const int words = s.beginReadArray("pronunciations");
    for (int i = 0; i < words; ++i) {
        s.setArrayIndex(i);
        pronunciations.append(qMakePair(s.value("word").toString(), s.value("sound").toString()));
    }
    s.endArray();
    m_pronunciationBlock->setEntries(pronunciations);

    m_identityBlock->setIdentityNotes(s.value("identityNotes").toString());

    m_voiceHistory = s.value("voiceHistory").toStringList();
    m_lockEnabled  = s.value("lockEnabled", false).toBool();
    m_lockMinutes  = s.value("lockMinutes", 0).toInt();

    m_presetUsage = s.value("presetUsage").value<QMap<QString,int>>();
    m_voiceUsage  = s.value("voiceUsage").value<QMap<QString,int>>();
    m_rateSum     = s.value("rateSum", 0).toInt();
    m_pitchSum    = s.value("pitchSum", 0).toInt();
    m_volumeSum   = s.value("volumeSum", 0).toInt();
    m_shapingSamples = s.value("shapingSamples", 0).toInt();
}

void AACSpeechSettingsScreen::saveSoon()
{
    if (!m_saveTimer.isActive())
        m_saveTimer.start();
}

void AACSpeechSettingsScreen::saveSettings() const
{
    QSettings s(settingsPathForProfile(m_profileId), QSettings::IniFormat);

    s.setValue("presetIndex", m_presetsBlock->currentPresetIndex());
    s.setValue("rate",   m_shapingBlock->rate());
    s.setValue("pitch",  m_shapingBlock->pitch());
    s.setValue("volume", m_shapingBlock->volume());
    s.setValue("voiceName", m_voiceName);
    s.setValue("voiceLocale", m_voiceLocale);
    s.setValue("outputDevice", m_outputBlock->device());
    s.setValue("outputDeviceName", m_outputBlock->deviceName());
    s.setValue("fatigueMode", m_typingBlock->fatigueMode());

    s.remove("pronunciations");
    const auto pronunciations = m_pronunciationBlock->entries();
    s.beginWriteArray("pronunciations", int(pronunciations.size()));
    for (int i = 0; i < pronunciations.size(); ++i) {
        s.setArrayIndex(i);
        s.setValue("word", pronunciations.at(i).first);
        s.setValue("sound", pronunciations.at(i).second);
    }
    s.endArray();

    s.setValue("identityNotes", m_identityBlock->identityNotes());

    s.setValue("voiceHistory", m_voiceHistory);
    s.setValue("lockEnabled", m_lockEnabled);
    s.setValue("lockMinutes", m_lockMinutes);

    s.setValue("presetUsage", QVariant::fromValue(m_presetUsage));
    s.setValue("voiceUsage",  QVariant::fromValue(m_voiceUsage));
    s.setValue("rateSum",     m_rateSum);
    s.setValue("pitchSum",    m_pitchSum);
    s.setValue("volumeSum",   m_volumeSum);
    s.setValue("shapingSamples", m_shapingSamples);
}

void AACSpeechSettingsScreen::recordVoiceUsage(const QString &presetId,
                                               const QString &voiceName)
{
    if (!presetId.isEmpty())
        m_presetUsage[presetId] += 1;
    if (!voiceName.isEmpty())
        m_voiceUsage[voiceName] += 1;
}

void AACSpeechSettingsScreen::recordShapingSample(int rate, int pitch, int volume)
{
    m_rateSum   += rate;
    m_pitchSum  += pitch;
    m_volumeSum += volume;
    m_shapingSamples += 1;
}

// ------------------------------------------------------------
// JSON export/import (sketch; adapt to your existing logic)
// ------------------------------------------------------------

QByteArray AACSpeechSettingsScreen::exportProfileJson() const
{
    QJsonObject root;
    root["presetIndex"] = m_presetsBlock->currentPresetIndex();
    root["rate"]   = m_shapingBlock->rate();
    root["pitch"]  = m_shapingBlock->pitch();
    root["volume"] = m_shapingBlock->volume();
    root["voiceName"] = m_voiceName;
    root["voiceLocale"] = m_voiceLocale;
    root["typingMode"] = int(m_typingBlock->mode());
    root["fatigueMode"] = m_typingBlock->fatigueMode();

    QJsonArray pronunciations;
    for (const auto &entry : m_pronunciationBlock->entries())
        pronunciations.append(QJsonObject{{"word", entry.first}, {"sound", entry.second}});
    root["pronunciations"] = pronunciations;

    QJsonArray history;
    for (const QString &v : m_voiceHistory)
        history.append(v);
    root["voiceHistory"] = history;

    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool AACSpeechSettingsScreen::importProfileJson(const QByteArray &data)
{
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject())
        return false;
    const QJsonObject root = doc.object();

    const QSignalBlocker quiet(m_presetsBlock); // the file has the person's own numbers, which count
    m_presetsBlock->setCurrentPresetIndex(root.value("presetIndex").toInt(0));
    m_shapingBlock->setRate(root.value("rate").toInt(0));
    m_shapingBlock->setPitch(root.value("pitch").toInt(0));
    m_shapingBlock->setVolume(root.value("volume").toInt(100));

    const int mode = root.value("typingMode").toInt(int(AACSpeechConfig::SpeakNone));
    const bool fatigue = root.value("fatigueMode").toBool(false);
    m_aac->setSpeakAsYouType(static_cast<AACSpeechConfig::SpeakAsYouTypeMode>(mode));
    m_typingBlock->setFatigueMode(fatigue);

    // A file from before the table was saved leaves the words that are here
    if (root.contains("pronunciations")) {
        QList<QPair<QString, QString>> pronunciations;
        const QJsonArray saved = root.value("pronunciations").toArray();
        for (const QJsonValue &v : saved)
            pronunciations.append(qMakePair(v["word"].toString(), v["sound"].toString()));
        m_pronunciationBlock->setEntries(pronunciations);
    }

    m_voiceHistory.clear();
    const QJsonArray history = root.value("voiceHistory").toArray();
    for (const QJsonValue &v : history)
        m_voiceHistory.append(v.toString());

    // A file without a voice, or with one that is not on this device, leaves the voice alone
    chooseVoice(m_voiceResolver.findByName(root.value("voiceName").toString(),
                                           root.value("voiceLocale").toString()));
    applyCurrentShapingToTts();

    updateHistoryBlock();
    updateAnalyticsBlock();
    return true;
}

// ------------------------------------------------------------
// Slots
// ------------------------------------------------------------

void AACSpeechSettingsScreen::onPresetChanged(int index)
{
    applyPreset(index);
    updateAnalyticsBlock();
}

void AACSpeechSettingsScreen::onVoiceChanged(int index)
{
    applyVoiceByIndex(index);
}

void AACSpeechSettingsScreen::onShapingChanged()
{
    applyCurrentShapingToTts();
    updateAnalyticsBlock();
}

void AACSpeechSettingsScreen::onPreviewRequested(int speedPreset)
{
    m_aac->speechEngine()->speakPreview(tr("This is my voice."), speedPreset * 0.3);
}

void AACSpeechSettingsScreen::onTypingModeChanged(AACSpeechConfig::SpeakAsYouTypeMode mode)
{
    m_aac->setSpeakAsYouType(mode);
}

void AACSpeechSettingsScreen::onFatigueModeChanged(bool on)
{
    emit fatigueModeChanged(on);
    saveSoon();
}

void AACSpeechSettingsScreen::onPhrasePreviewRequested(const QString &text)
{
    m_aac->speechEngine()->speak(text); // a message, so it is said at once
}

void AACSpeechSettingsScreen::onHistoryItemSelected(int index)
{
    if (index < 0 || index >= m_voiceHistory.size())
        return;
    chooseVoice(m_voiceResolver.findByName(m_voiceHistory.at(index)));
}

void AACSpeechSettingsScreen::onLockChanged(bool locked)
{
    m_lockEnabled = locked;
    m_voiceBlock->setLocked(locked);
    saveSoon();
}

void AACSpeechSettingsScreen::onLockTimerChanged(int minutes)
{
    m_lockMinutes = minutes;
    saveSoon();
}

void AACSpeechSettingsScreen::onRecoveryRequested()
{
    if (!m_voiceHistory.isEmpty())
        chooseVoice(m_voiceResolver.findByName(m_voiceHistory.first()));
}

void AACSpeechSettingsScreen::onExportRequested()
{
    const QByteArray json = exportProfileJson();
    QFile f(exportPathForProfile(m_profileId));
    if (f.open(QIODevice::WriteOnly))
        f.write(json);
}

void AACSpeechSettingsScreen::onImportRequested()
{
    QFile f(exportPathForProfile(m_profileId));
    if (!f.open(QIODevice::ReadOnly))
        return;
    importProfileJson(f.readAll());
}

void AACSpeechSettingsScreen::onSnapshotRequested()
{
    const QByteArray json = exportProfileJson();
    QGuiApplication::clipboard()->setText(QString::fromUtf8(json));
}

void AACSpeechSettingsScreen::onQrRequested()
{
    const QByteArray json = exportProfileJson();
    QGuiApplication::clipboard()->setText(QString::fromUtf8(json));
}

AACSpeechSettingsScreen::Resettable AACSpeechSettingsScreen::resettable() const
{
    return {m_presetsBlock->currentPresetIndex(),
            m_shapingBlock->rate(), m_shapingBlock->pitch(), m_shapingBlock->volume(),
            m_pronunciationBlock->entries(), m_outputBlock->device(), m_outputBlock->deviceName(),
            m_typingBlock->mode(), m_typingBlock->fatigueMode(),
            m_voiceHistory, m_lockEnabled, m_lockMinutes, m_presetUsage, m_voiceUsage,
            m_rateSum, m_pitchSum, m_volumeSum, m_shapingSamples};
}

void AACSpeechSettingsScreen::hideEvent(QHideEvent *event)
{
    if (!event->spontaneous()) {
        m_beforeReset.reset();
        m_resetBlock->showPutBack(false);
    }
    AACScreenBase::hideEvent(event);
}

void AACSpeechSettingsScreen::onPutBackRequested()
{
    if (!m_beforeReset)
        return;
    const Resettable before = *std::exchange(m_beforeReset, std::nullopt);
    {
        const QSignalBlocker quiet(m_presetsBlock); // their own numbers count
        m_presetsBlock->setCurrentPresetIndex(before.preset);
    }
    m_shapingBlock->setRate(before.rate);
    m_shapingBlock->setPitch(before.pitch);
    m_shapingBlock->setVolume(before.volume);
    m_pronunciationBlock->setEntries(before.pronunciations);
    m_outputBlock->setDevice(before.device, before.deviceName);
    m_typingBlock->setMode(before.mode);
    m_typingBlock->setFatigueMode(before.fatigue);
    m_voiceHistory = before.voiceHistory;
    m_lockEnabled = before.lockEnabled;
    m_lockMinutes = before.lockMinutes;
    m_presetUsage = before.presetUsage;
    m_voiceUsage = before.voiceUsage;
    m_rateSum = before.rateSum;
    m_pitchSum = before.pitchSum;
    m_volumeSum = before.volumeSum;
    m_shapingSamples = before.samples;

    updateHistoryBlock();
    updateAnalyticsBlock();
    applyCurrentShapingToTts();

    m_aac->focusManager()->focusOn(m_resetBlock->resetKey());
    m_resetBlock->showPutBack(false);
    m_aac->focusManager()->controlsChanged();
    if (!m_aac->modes().fatigueMode || QAccessible::isActive())
        m_aac->speechEngine()->speakNotification(tr("Your speech settings are back"));
}

void AACSpeechSettingsScreen::onResetRequested()
{
    // Pressing it twice must not lose what they had
    const Resettable now = resettable();
    if (!m_beforeReset || !(now == m_afterReset))
        m_beforeReset = now;

    m_presetsBlock->setCurrentPresetIndex(0);
    m_shapingBlock->setRate(0);
    m_shapingBlock->setPitch(0);
    m_shapingBlock->setVolume(100);
    m_pronunciationBlock->setEntries({});
    m_outputBlock->setDevice(QString(), QString());
    m_typingBlock->setMode(AACSpeechConfig::SpeakNone);
    m_typingBlock->setFatigueMode(false);
    m_voiceHistory.clear();
    m_lockEnabled = false;
    m_lockMinutes = 0;
    m_presetUsage.clear();
    m_voiceUsage.clear();
    m_rateSum = m_pitchSum = m_volumeSum = m_shapingSamples = 0;

    updateHistoryBlock();
    updateAnalyticsBlock();
    applyCurrentShapingToTts();

    m_afterReset = resettable();
    m_resetBlock->showPutBack(true);
    m_aac->focusManager()->controlsChanged();
    if (!m_aac->modes().fatigueMode || QAccessible::isActive())
        m_aac->speechEngine()->speakNotification(tr("Speech settings are back to normal. You can put yours back."));
}

void AACSpeechSettingsScreen::onTtsStateChanged(AACSpeechOutput::State)
{
    updateStatusBlock();
}
