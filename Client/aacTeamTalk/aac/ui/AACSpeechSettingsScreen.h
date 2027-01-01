#pragma once

#include "AACScreenBase.h"
#include <QVector>
#include <QLocale>
#include <QMap>
#include <QDateTime>
#include <QTimer>

class AACComboBox;
class AACSlider;
class QLabel;
class QBoxLayout;
class QVBoxLayout;
class AACTextField;

class AACKeyButton;
class AACPagedArea;
class AACToggle;

/*
 * AACVoiceResolver / AACPresetEngine / AACSpeechSafety
 * (unchanged from your original header)
 */
class AACVoiceResolver
{
public:
    struct VoiceInfo {
        AACVoice voice;
        QString label;
    };

    void setVoices(const QList<AACVoice> &voices);
    const QVector<VoiceInfo> &voiceInfos() const { return m_voiceInfos; }
    bool hasVoices() const { return !m_voiceInfos.isEmpty(); }

    int findByNameFragment(const QString &fragment) const;
    int findByName(const QString &name, const QString &locale = QString()) const;
    int findClosestByLocaleHint(QLocale::Language lang,
                                QLocale::Country country = QLocale::AnyCountry) const;

    int fallbackIndex() const { return m_voiceInfos.isEmpty() ? -1 : 0; }

private:
    QVector<VoiceInfo> m_voiceInfos;
};

class AACPresetEngine
{
public:
    struct Preset {
        const char *id;
        const char *label;
        const char *preferredVoiceName;
        int rate;
        int pitch;
        int volume;
        const char *category;
        const char *description;
    };

    AACPresetEngine();

    int presetCount() const { return m_presetCount; }
    const Preset &presetAt(int index) const { return m_presets[index]; }
    int indexForId(const QString &id) const;

    static double mapRateToTts(int rate);
    static double mapPitchToTts(int pitch);
    static double mapVolumeToTts(int volume);

private:
    const Preset *m_presets = nullptr;
    int m_presetCount = 0;
};

class AACSpeechSafety
{
public:
    QString statusForState(AACSpeechOutput::State state,
                           bool hasVoices) const;

    QString noVoicesDetail() const;
    QString engineErrorDetail() const;
};

/*
 * AAC‑native flat blocks
 * (all QGroupBox removed, all checkboxes → AACToggle, all buttons → AACKeyButton)
 */

class AACSpeechIdentityBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechIdentityBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setCurrentVoiceInfo(const QString &name,
                             const QString &locale,
                             const QString &engine,
                             const QString &category);
    QStringList details() const; // to be said
    void setIdentityNotes(const QString &notes);
    QString identityNotes() const;

signals:
    void notesEdited();
    void sayDetailsRequested();

private:
    AACAccessibilityManager *m_aac = nullptr;
    QLabel    *m_voiceNameLabel = nullptr;
    QLabel    *m_localeLabel = nullptr;
    QLabel    *m_engineLabel = nullptr;
    QLabel    *m_categoryLabel = nullptr;
    AACTextField *m_notesEdit = nullptr;
};

class AACSpeechPresetsBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechPresetsBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void populatePresets(const AACPresetEngine &engine);
    void setCurrentPresetIndex(int index);
    int currentPresetIndex() const;

signals:
    void presetChanged(int index);

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACComboBox *m_presetCombo = nullptr;
    QLabel    *m_presetDescription = nullptr;

private slots:
    void onPresetComboChanged(int index);
};

class AACSpeechVoiceBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechVoiceBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setVoices(const QVector<AACVoiceResolver::VoiceInfo> &infos);
    void setHasVoices(bool has);
    void setCurrentVoiceIndex(int index);
    int currentVoiceIndex() const;

    void setStabilityInfo(int voiceCount, const QString &lastChange);
    void setSafeMode(bool safeMode, const QString &detail);

    void setLocked(bool locked);

signals:
    void voiceChanged(int index);
    void recheckRequested();

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACComboBox  *m_voiceCombo = nullptr;
    QLabel     *m_stabilityLabel = nullptr;
    QLabel     *m_safeModeLabel = nullptr;
    AACKeyButton  *m_recheckButton = nullptr;
    bool        m_locked = false;

private slots:
    void onVoiceComboChanged(int index);
    void onRecheckClicked();
};

// Where speech is played: on the speakers or headphones the person chooses
class AACSpeechOutputBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechOutputBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setDevice(const QString &id, const QString &name); // empty for the computer's own
    QString device() const { return m_device; }
    QString deviceName() const { return m_deviceName; }

signals:
    void deviceChosen();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void showDevices(); // also what is plugged in or out while the screen is open

    AACAccessibilityManager *m_aac = nullptr;
    AACComboBox *m_combo = nullptr;
    QLabel *m_missingLabel = nullptr;
    QTimer m_lookAgain;
    QList<AACOutputDevice> m_devices; // in the same order as the list
    QString m_device;
    QString m_deviceName; // remembered, to say what is missing

private slots:
    void onDeviceChanged(int index);
};

class AACSpeechShapingBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechShapingBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setRate(int v);
    void setPitch(int v);
    void setVolume(int v);

    int rate() const;
    int pitch() const;
    int volume() const;

    // The preview keys, the innermost row first, for AACPagedArea::arrangeRow()
    QList<QBoxLayout*> previewRows() const { return {m_speedsRow, m_previewRow}; }

signals:
    void shapingChanged();
    void previewRequested(int speedPreset);

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACSlider *m_rateSlider = nullptr;
    AACSlider *m_pitchSlider = nullptr;
    AACSlider *m_volumeSlider = nullptr;

    AACKeyButton *m_previewButton = nullptr;
    AACKeyButton *m_previewSlowButton = nullptr;
    AACKeyButton *m_previewFastButton = nullptr;
    QBoxLayout *m_previewRow = nullptr;
    QBoxLayout *m_speedsRow = nullptr;

private slots:
    void onSliderChanged();
    void onPreviewClicked();
    void onPreviewSpeedClicked();
};

class AACSpeechTypingBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechTypingBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setMode(AACSpeechConfig::SpeakAsYouTypeMode mode);
    AACSpeechConfig::SpeakAsYouTypeMode mode() const;

    void setFatigueMode(bool on);
    bool fatigueMode() const;

signals:
    void typingModeChanged(AACSpeechConfig::SpeakAsYouTypeMode mode);
    void fatigueModeChanged(bool on);

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACComboBox *m_modeCombo = nullptr;
    AACToggle *m_fatigueToggle = nullptr;

private slots:
    void onModeChanged(int index);
    void onFatigueChanged(bool on);
};

class AACSpeechPronunciationBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechPronunciationBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setEntries(const QList<QPair<QString, QString>> &entries);
    QList<QPair<QString, QString>> entries() const;

signals:
    void entriesEdited();

private:
    // Two text boxes. There is always one empty pair at the end, so the table never runs out.
    struct Entry {
        AACTextField *word = nullptr;
        AACTextField *sound = nullptr;
    };
    void addEntry(const QString &word = QString(), const QString &sound = QString());
    void keepOneEmpty();

    AACAccessibilityManager *m_aac = nullptr;
    QVBoxLayout *m_table = nullptr;
    QVector<Entry> m_entries;
};

class AACSpeechPhrasesBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechPhrasesBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

signals:
    void previewPhraseRequested(const QString &text);

private slots:
    void onIdentityPhraseClicked();
    void onAssistPhraseClicked();
    void onPleaseWaitPhraseClicked();
    void onEmergencyHelpClicked();
    void onEmergencyDangerClicked();

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACKeyButton *m_identityBtn = nullptr;
    AACKeyButton *m_assistBtn = nullptr;
    AACKeyButton *m_waitBtn = nullptr;
    AACKeyButton *m_emergencyHelpBtn = nullptr;
    AACKeyButton *m_emergencyDangerBtn = nullptr;
};

class AACSpeechHistoryRecoveryBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechHistoryRecoveryBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setHistory(const QStringList &items);
    void setLockEnabled(bool locked);
    bool lockEnabled() const;
    void setLockTimerMinutes(int minutes);
    int lockTimerMinutes() const;

signals:
    void historyItemSelected(int index);
    void lockChanged(bool locked);
    void lockTimerChanged(int minutes);
    void recoveryRequested();

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACComboBox  *m_historyCombo = nullptr;
    AACToggle  *m_lockToggle = nullptr;
    AACComboBox  *m_lockTimerCombo = nullptr;
    AACKeyButton  *m_recoverButton = nullptr;

private slots:
    void onHistoryChanged(int index);
    void onLockChanged(bool on);
    void onLockTimerChanged(int index);
    void onRecoverClicked();
};

class AACSpeechExportBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechExportBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

signals:
    void exportRequested();
    void importRequested();
    void snapshotRequested();
    void qrRequested();

private slots:
    void onExportClicked();
    void onImportClicked();
    void onSnapshotClicked();
    void onQrClicked();

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACKeyButton *m_exportButton = nullptr;
    AACKeyButton *m_importButton = nullptr;
    AACKeyButton *m_snapshotButton = nullptr;
    AACKeyButton *m_qrButton = nullptr;
};

class AACSpeechAnalyticsBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechAnalyticsBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setMostUsedPreset(const QString &name);
    void setMostUsedVoice(const QString &name);
    void setAverageRate(int v);
    void setAveragePitch(int v);
    void setAverageVolume(int v);
    QStringList details() const; // to be said

private:
    AACAccessibilityManager *m_aac = nullptr;
    QLabel *m_presetLabel = nullptr;
    QLabel *m_voiceLabel = nullptr;
    QLabel *m_rateLabel = nullptr;
    QLabel *m_pitchLabel = nullptr;
    QLabel *m_volumeLabel = nullptr;
};

class AACSpeechResetBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechResetBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void showPutBack(bool show);
    AACKeyButton *resetKey() const { return m_resetButton; }

signals:
    void resetRequested();
    void putBackRequested();

private slots:
    void onResetClicked();

private:
    AACAccessibilityManager *m_aac = nullptr;
    AACKeyButton *m_resetButton = nullptr;
    AACKeyButton *m_putBackButton = nullptr;
};

class AACSpeechStatusBlock : public QWidget
{
    Q_OBJECT
public:
    explicit AACSpeechStatusBlock(AACAccessibilityManager *aac, QWidget *parent = nullptr);

    void setStatusText(const QString &text);
    void setDetailText(const QString &text);
    QStringList details() const; // to be said

private:
    AACAccessibilityManager *m_aac = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_detailLabel = nullptr;
};

/*
 * AACSpeechSettingsScreen — AACScreenBase version
 */
// It opens as a list of sections, like AAC Settings. Each key opens its own settings.
class AACSpeechSettingsScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSpeechSettingsScreen(AACAccessibilityManager *aac, QWidget *parent = nullptr);
    ~AACSpeechSettingsScreen() override;

    void setProfileId(const QString &profileId);

    bool fatigueMode() const;
    // From a section to the list, and from the list out of the settings
    bool goBack() override;
    // F2 and the menu always start there
    void showList();

signals:
    void fatigueModeChanged(bool on);
    void backRequested();

private slots:
    void onPresetChanged(int index);
    void onVoiceChanged(int index);
    void onShapingChanged();
    void onPreviewRequested(int speedPreset);
    void onTypingModeChanged(AACSpeechConfig::SpeakAsYouTypeMode mode);
    void onFatigueModeChanged(bool on);
    void onPhrasePreviewRequested(const QString &text);
    void onHistoryItemSelected(int index);
    void onLockChanged(bool locked);
    void onLockTimerChanged(int minutes);
    void onRecoveryRequested();
    void onExportRequested();
    void onImportRequested();
    void onSnapshotRequested();
    void onQrRequested();
    void onResetRequested();
    void onPutBackRequested();
    void onTtsStateChanged(AACSpeechOutput::State state);

private:
    void setupUi();
    void connectSignals();

    struct Section
    {
        QString name;
        QString help;
        QList<QWidget*> blocks;
        AACKeyButton *opener = nullptr; // its key in the list
    };
    void addSection(const QString &name, const QString &help, const QList<QWidget*> &blocks);
    void openSection(int section);
    void sayVoiceDetails();

    void reloadVoices();
    void updateIdentityBlock();
    void updateVoiceBlock();
    void updateStatusBlock();
    void updateAnalyticsBlock();
    void updateHistoryBlock();

    void applyPreset(int index);
    void applyCurrentShapingToTts();
    void applyVoiceByIndex(int index);
    void chooseVoice(int index);
    void restoreVoice();
    void useForSpeaking();
    int  resolveVoiceIndexForPreset(const AACPresetEngine::Preset &preset) const;
    void rememberCurrentVoiceIndex();

    void loadSettings();
    void saveSettings() const;
    void saveSoon();

    void recordVoiceUsage(const QString &presetId, const QString &voiceName);
    void recordShapingSample(int rate, int pitch, int volume);

    QByteArray exportProfileJson() const;
    bool importProfileJson(const QByteArray &data);

    // AACScreenAdapter overrides
    QList<QWidget*> interactiveWidgets() const override;
    void hideEvent(QHideEvent *event) override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;
    QString contextualHelp() const override;
    QString shortHelp() const override { return screenLevelHelp(); }
    QString screenLevelHelp() const override;
    QString contextualHelpForElement(const QString &id) const override;

private:
    AACPagedArea *m_area = nullptr;
    QVBoxLayout *m_rootLayout = nullptr;
    QVector<Section> m_sections; // the first is the list
    int m_section = 0;

    QTimer m_saveTimer;

    // Everything that Reset changes
    struct Resettable
    {
        int preset = 0, rate = 0, pitch = 0, volume = 100;
        QList<QPair<QString, QString>> pronunciations;
        QString device, deviceName;
        AACSpeechConfig::SpeakAsYouTypeMode mode = AACSpeechConfig::SpeakNone;
        bool fatigue = false;
        QStringList voiceHistory;
        bool lockEnabled = false;
        int lockMinutes = 0;
        QMap<QString, int> presetUsage, voiceUsage;
        int rateSum = 0, pitchSum = 0, volumeSum = 0, samples = 0;
        bool operator==(const Resettable &) const = default;
    };
    Resettable resettable() const;
    std::optional<Resettable> m_beforeReset; // until they leave
    Resettable m_afterReset;

    AACVoiceResolver m_voiceResolver;
    AACPresetEngine  m_presetEngine;
    AACSpeechSafety  m_safety;

    bool        m_hasVoices = false;
    int         m_lastVoiceIndex = -1;
    QString     m_voiceName;   // the voice the person chose, even while it is not on the device
    QString     m_voiceLocale;
    QString     m_profileId = QStringLiteral("default");
    QDateTime   m_lastVoiceChange;

    QMap<QString, int> m_presetUsage;
    QMap<QString, int> m_voiceUsage;
    int m_rateSum = 0;
    int m_pitchSum = 0;
    int m_volumeSum = 0;
    int m_shapingSamples = 0;

    QStringList m_voiceHistory;
    bool        m_lockEnabled = false;
    int         m_lockMinutes = 0;
    QDateTime   m_lockUntil;

    // Blocks
    AACSpeechIdentityBlock        *m_identityBlock = nullptr;
    AACSpeechPresetsBlock         *m_presetsBlock = nullptr;
    AACSpeechVoiceBlock           *m_voiceBlock = nullptr;
    AACSpeechOutputBlock          *m_outputBlock = nullptr;
    AACSpeechShapingBlock         *m_shapingBlock = nullptr;
    AACSpeechTypingBlock          *m_typingBlock = nullptr;
    AACSpeechPronunciationBlock   *m_pronunciationBlock = nullptr;
    AACSpeechPhrasesBlock         *m_phrasesBlock = nullptr;
    AACSpeechHistoryRecoveryBlock *m_historyBlock = nullptr;
    AACSpeechExportBlock          *m_exportBlock = nullptr;
    AACSpeechAnalyticsBlock       *m_analyticsBlock = nullptr;
    AACSpeechResetBlock           *m_resetBlock = nullptr;
    AACSpeechStatusBlock          *m_statusBlock = nullptr;

    AACKeyButton                  *m_back = nullptr;
};
