#include "AppSettingsScreen.h"
#include "AACFocusManager.h"
#include "AACToggle.h"
#include "AACTextField.h"
#include "AACFramework.h"
#include "AACPagedArea.h"
#include "aac/core/AACSetupConfig.h"

#include <QVBoxLayout>
#include <QLabel>
#include <QShowEvent>
#include "AACComboBox.h"

#include "AACKeyButton.h"
#include "AACTranslations.h"
#include <QAccessible>
#include <algorithm>

AppSettingsScreen::AppSettingsScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    // --- AAC-native title bar ---
    setScreenTitle(tr("App Settings."));

    // --- Root layout ---
    // What does not fit is on the next screenful, so the keys stay big on every display
    m_column = AACPagedArea::fill(this, m_aac);
    QVBoxLayout* layout = m_column;
    layout->setSpacing(16);

    auto addTitle = [&](const QString& words) {
        auto* title = new QLabel(words, this);
        title->setProperty("aacBlockTitle", true);
        title->setWordWrap(true);
        layout->addWidget(title);
    };

    // The label is above its control, so that both fit on a narrow display
    auto addField = [&](const QString& label, const QString& name, QWidget* field) {
        auto* both = new QWidget(this);
        both->setProperty("aacTogether", true); // see AACPagedArea
        auto* column = new QVBoxLayout(both);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(4);

        auto* lbl = new QLabel(label, both);
        lbl->setWordWrap(true);
        column->addWidget(lbl);

        field->setAccessibleName(name);
        field->setMinimumHeight(AACPagedArea::KeyHeight);
        column->addWidget(field);

        layout->addWidget(both);
        registerInteractive(field);
    };

    auto addToggle = [&](const QString& words) {
        auto* toggle = new AACToggle(m_aac, this);
        toggle->setText(words);
        layout->addWidget(toggle);
        registerInteractive(toggle);
        connect(toggle, &AACToggle::activated, this, &AppSettingsScreen::applyToggles);
        return toggle;
    };

    // =====================================================
    //  PROFILE
    // =====================================================
    addTitle(tr("Profile"));

    m_nickname = new AACTextField(m_aac, this);
    m_nickname->setInputMethodHints(Qt::ImhNoPredictiveText);
    addField(tr("Nickname:"), tr("Nickname"), m_nickname);

    // =====================================================
    //  INTERACTION
    // =====================================================
    //: A heading for how the app works with the person using it
    addTitle(tr("Interaction"));

    m_autoReconnect = addToggle(tr("Reconnect automatically")); // the same words as in AAC Settings
    m_helpMode = addToggle(tr("Speak help when entering screens"));

    // ⭐ Sub‑label under Help Mode toggle
    auto* helpSublabel = new QLabel(
        tr("Automatically speaks guidance when entering screens."),
        this
    );
    helpSublabel->setWordWrap(true);
    QFont helpFont = helpSublabel->font();
    helpFont.setPointSizeF(10);
    helpSublabel->setFont(helpFont);
    layout->addWidget(helpSublabel);

    // ⭐ Learn more about Help Mode
    auto* helpInfo = new AACKeyButton(tr("Learn more about Help Mode"), m_aac, this);
    layout->addWidget(helpInfo);
    registerInteractive(helpInfo);

    connect(helpInfo, &AACKeyButton::keyActivated, this, [this]() {
        const QString about = tr("Help Mode automatically speaks guidance when entering screens. "
                                 "Press Shift+F12 at any time to hear contextual help.");
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakNotification(about);
    });

    // =====================================================
    //  APPEARANCE SECTION
    // =====================================================
    addTitle(tr("Appearance"));

    m_theme = new AACComboBox(m_aac, this);
    m_theme->addItem(tr("System default"));
    //: Light colours, not a lamp or a weight
    m_theme->addItem(tr("Light"));
    //: Dark colours
    m_theme->addItem(tr("Dark"));
    m_theme->setMaxVisibleItems(10);
    addField(tr("Theme:"), tr("Theme"), m_theme);

    // =====================================================
    //  LANGUAGE SECTION
    // =====================================================
    if (languageShown()) {
        addTitle(tr("Language"));

        m_language = new AACComboBox(m_aac, this);
        m_language->addItem(tr("Same as this computer"), QString());
        QStringList codes = AACTranslations::languages();
        codes << QStringLiteral("en");
        std::sort(codes.begin(), codes.end(), [](const QString& a, const QString& b) {
            return AACTranslations::ownName(a).localeAwareCompare(AACTranslations::ownName(b)) < 0;
        });
        // Its own name is for whoever reads it. The app's name for it is for a voice that cannot say that.
        for (const QString& code : std::as_const(codes)) {
            const QString own = AACTranslations::ownName(code);
            const QString name = AACTranslations::name(code);
            m_language->addItem(own == name ? own : QStringLiteral("%1, %2").arg(own, name), code);
        }
        m_language->setMaxVisibleItems(10);
        addField(tr("Language:"), tr("Language"), m_language);

        // Always there, so nothing moves when they choose another
        const QString when = tr("A new language starts the next time you open the app.");
        m_language->setAccessibleDescription(when);
        auto* languageSublabel = new QLabel(when, this);
        languageSublabel->setWordWrap(true);
        languageSublabel->setFont(helpFont);
        layout->addWidget(languageSublabel);
    }

    // =====================================================
    //  ACTION BUTTONS
    // =====================================================

    // Save button
    //: A key that keeps the changes
    m_saveButton = new AACKeyButton(tr("Save"), m_aac, this);
    layout->addWidget(m_saveButton);
    registerInteractive(m_saveButton, true);

    // Back button. It stays in Ultra-Minimal Mode, so that there is always a way out.
    m_backButton = new AACKeyButton(tr("Back"), m_aac, this);
    layout->addWidget(m_backButton);
    registerInteractive(m_backButton, true);

    layout->addStretch();

    // Signals
    connect(m_backButton, &AACKeyButton::keyActivated, this, &AppSettingsScreen::backRequested);
    connect(m_saveButton, &AACKeyButton::keyActivated, this, &AppSettingsScreen::applySettings);
    // Auto-reconnect is also in AAC Settings
    connect(m_aac, &AACAccessibilityManager::modesChanged, this, &AppSettingsScreen::showToggles);
    // Coming back must not undo what has not been saved yet
    connect(m_aac, &AACAccessibilityManager::changeValueRequested, this, [this](QWidget* control) {
        m_changing = isAncestorOf(control);
    });
    connect(m_aac->focusManager(), &AACFocusManager::writingRequested, this, [this](QWidget* box) {
        m_changing = isAncestorOf(box);
    });
    showToggles();
}

QString AppSettingsScreen::shortHelp() const
{
    if (m_language)
        return tr("App settings. Change your nickname, reconnecting, Help Mode, theme and language. Press Save when done.");
    return tr("App settings. Change your nickname, reconnecting, Help Mode and theme. Press Save when done.");
}

QString AppSettingsScreen::contextualHelp() const
{
    if (m_language)
        return tr("App Settings. "
                  "Write your nickname, choose a light or dark theme and the language of the app, "
                  "and press Save to keep them. "
                  "A new language starts the next time you open the app. "
                  "Reconnect automatically, and Speak help when entering screens, "
                  "work as soon as you turn them on or off. "
                  "Press F1 for AAC Settings. "
                  "Press F2 for Speech Settings. "
                  "Press Escape to go back.");
    return tr("App Settings. "
               "Write your nickname, choose a light or dark theme, and press Save to keep them. "
               "Reconnect automatically, and Speak help when entering screens, "
               "work as soon as you turn them on or off. "
               "Press F1 for AAC Settings. "
               "Press F2 for Speech Settings. "
               "Press Escape to go back.");
}

QLayout* AppSettingsScreen::rootLayout() const
{
    return m_column;
}

// Shows what is really saved each time the screen is opened
void AppSettingsScreen::showEvent(QShowEvent* event)
{
    if (!event->spontaneous() && !m_changing) { // not when the window was only minimised
        const auto& profile = m_aac->userProfile();
        m_nickname->setText(profile.nickname);
        m_theme->setCurrentIndex(profile.theme);
        if (m_language)
            m_language->setCurrentIndex(qMax(0, m_language->findData(profile.language)));
    }
    if (!event->spontaneous())
        m_changing = false;
    AACScreenBase::showEvent(event);
}

void AppSettingsScreen::showToggles()
{
    const AACModeFlags modes = m_aac->modes();
    m_autoReconnect->setChecked(modes.autoReconnect);
    m_helpMode->setChecked(modes.helpMode);
}

// Each toggle says and plays its own change
void AppSettingsScreen::applyToggles()
{
    AACModeFlags modes = m_aac->modes();
    modes.autoReconnect = m_autoReconnect->isChecked();
    modes.helpMode = m_helpMode->isChecked();
    m_aac->setModes(modes);
}

QString AppSettingsScreen::aboutLanguage(const QString& before)
{
    const QString chosen = m_aac->userProfile().language;
    const QString next = AACTranslations::toUse(chosen);
    if (chosen == before || next == AACTranslations::inUse())
        return QString();

    const QString code = next.isEmpty() ? QStringLiteral("en") : next;
    const QString name = AACTranslations::name(code);
    //: %1 is a language, such as French
    QString words = tr("%1 starts the next time you open the app").arg(name);
    // A screen reader says the app's words in a voice of its own
    const AACSpeechEngine* speech = QAccessible::isActive() ? nullptr : m_aac->speechEngine();
    const QString problem = speech ? speech->voiceProblem(code, name) : QString();
    emit languageSaved(problem.isEmpty() ? words : problem, !problem.isEmpty());
    if (!problem.isEmpty())
        words += QStringLiteral(". ") + problem + QStringLiteral(". ") + speech->voiceAdvice(code);
    return words;
}

void AppSettingsScreen::applySettings()
{
    auto& profile = m_aac->userProfile();
    const QString languageBefore = profile.language;
    profile.nickname = m_nickname->text().trimmed();
    profile.theme    = m_theme->currentIndex();
    if (m_language)
        profile.language = m_language->currentData().toString();

    // --- Persist profile ---
    m_aac->saveProfile();
    m_aac->applyTheme();

    // ⭐ System‑priority announcement
    const QString language = aboutLanguage(languageBefore);
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(language.isEmpty() ? tr("Saved") : tr("Saved") + QStringLiteral(". ") + language,
                                                 SpeechPriority::System);

    emit backRequested();
}
