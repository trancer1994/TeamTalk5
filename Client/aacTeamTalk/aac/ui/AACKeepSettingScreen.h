#pragma once

#include "AACFramework.h"
#include "AACScreenBase.h"

#include <QPointer>
#include <QTimer>
#include <functional>
#include <optional>

class AACKeyButton;
class QLabel;

// How hard a sip or puff has to be, which buttons they are, and how long a finger has to be held.
// Someone who uses the app with these could shut themselves out by setting them wrong.
struct AACStrengths
{
    int sip = 0;
    int puff = 0;
    int sensitivity = 0;
    AACBreathSettings breaths;
    int touchHold = 0;
    // Set when somebody has only shown a sip, or only a puff, because they may not have the other
    enum class Only { Both, Sip, Puff } only = Only::Both;

    static AACStrengths of(const AACModeFlags& modes);
    void giveTo(AACAccessibilityManager* aac) const;
    bool sameBreaths(const AACStrengths& other) const
    {
        return sip == other.sip && puff == other.puff && sensitivity == other.sensitivity && breaths == other.breaths;
    }
    bool operator==(const AACStrengths& other) const { return sameBreaths(other) && touchHold == other.touchHold; }
};

// "Keep this setting?" With no answer, the old setting comes back.
// A sip then a puff keeps it, whichever sip and puff choice they use, because that shows that
// both of them still work. A puff on its own puts it back. Somebody who has only shown one of
// them does that one twice.
class AACKeepSettingScreen : public AACScreenBase
{
    Q_OBJECT
public:
    static constexpr int Seconds = 30;

    AACKeepSettingScreen(const AACStrengths& before, AACStrengths::Only only, AACAccessibilityManager* aac, QWidget* parent = nullptr);
    // For dwell or scanning that has just been turned off, by itself or by a preset. The new
    // modes are being tried, see AACAccessibilityManager::tryModes. Pressing Keep it shows
    // that the person can still press keys, so a sip or a puff only does what it always does.
    AACKeepSettingScreen(const AACModeFlags& before, const QString& preset, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    // Somebody who uses dwell or scanning may have no other way to press a key
    static bool losesAccess(const AACModeFlags& before, const AACModeFlags& after);

    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }

signals:
    void kept();

protected:
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void build();
    void keep();
    bool takeSipOrPuff(bool puff);
    void tick();
    void showTime();
    void say(const QString& text);

    QString howToKeep() const;

    AACStrengths m_before;
    const std::optional<AACModeFlags> m_accessBefore;
    const AACStrengths::Only m_only;
    bool m_touchOnly = false; // only Touch hold delay has changed
    QString m_change; // such as "Sip is now 80. It was 50."
    AACKeyButton* m_keepKey = nullptr;
    QLabel* m_time = nullptr;
    QTimer m_second;
    int m_left = Seconds;
    bool m_kept = false;
    bool m_said = false;
};

// Watches the strengths, and asks about them once the person has stopped changing them. It only
// asks about Touch hold delay when a finger made it longer.
class AACStrengthGuard : public QObject
{
    Q_OBJECT
public:
    static constexpr int PauseMs = 5000;

    explicit AACStrengthGuard(AACAccessibilityManager* aac, QObject* parent = nullptr);

    // True while the person is in the settings. Other changes, such as another profile, are not asked about.
    std::function<bool()> inSettings;
    // False when a question would be in the way, so it waits
    std::function<bool()> canAsk;

    // Uses these strengths, and asks about them straight away. False when they are the same as
    // the ones that were kept.
    bool tryOut(const AACStrengths& strengths);

    // The old strengths, if the new ones have not been kept yet
    void putBack();

signals:
    void ask(AACKeepSettingScreen* screen);

private:
    void onModesChanged(const AACModeFlags& modes);
    void askNow();
    void keepShorterTouch(); // anybody who could hold for longer can still press keys

    AACAccessibilityManager* m_aac = nullptr;
    AACStrengths m_keptStrengths;
    AACStrengths m_last;
    QTimer m_pause;
    QPointer<AACKeepSettingScreen> m_screen;
};
