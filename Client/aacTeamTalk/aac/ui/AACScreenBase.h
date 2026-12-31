#pragma once
#include <QWidget>
#include <QList>
#include <QPointer>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QString>

#include "AACFramework.h"

// The base of every AAC screen: its title, help keys, controls, dwell and visual pulses.
class AACKeyButton;
class QLabel;

class AACScreenBase : public QWidget, public AACScreenAdapter
{
    Q_OBJECT
public:
    explicit AACScreenBase(AACAccessibilityManager* aac,
                           QWidget* parent = nullptr);

    ~AACScreenBase() override;

    // Title handling
    void setScreenTitle(const QString& title);
    void emitInitialTitle();

    // Help system (override in derived screens)
    QString screenLevelHelp() const override { return QString(); }
    virtual QString contextualHelp() const { return QString(); } // empty: it has none
    // What the keys of a real keyboard do here. Shift+F12 says it after contextualHelp(), and the
    // help in the menu has it on a page of its own.
    virtual QString keyboardHelp() const { return QString(); }
    // For fatigue mode. Empty: the main window has its short help, and it is right for all it shows.
    virtual QString shortHelp() const { return QString(); }
    QString contextualHelpForElement(const QString& id) const override {
        Q_UNUSED(id);
        return QString();
    }

    // AACScreenAdapter. Screens can list their own controls instead of registering them.
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;
    QWidget* predictiveStripContainer() const override { return nullptr; }

    // What Escape does here, the same as the Back key. The main window gets every key press
    // and calls this. False if this screen does not go back by itself.
    virtual bool goBack() { return false; }

    // Ultra-Minimal Mode hides what the screen can do without. Its More key shows that until the
    // person leaves, so nothing can be lost. A screen without a More key hides nothing.
    void setUltraMinimal(bool on) override;
    // Another screen opens on top of this one. They come back to it as it was.
    void keepMoreOpen();

    // Pulses the whole screen, or one control on it
    void applyVisualPulse(int strength);
    void applyVisualPulseTo(QWidget* target, int strength);

signals:
    void requestTitleChange(const QString& title);
    // A screen that was opened on top of another has been closed
    void closed();
    // Its Menu key was chosen, see AACMenuScreen::menuKey
    void menuRequested();

protected:
    // Instructions are headings. Longer messages have words of the ordinary size, so that they fit.
    static void showAsHeading(QLabel* label, bool heading);

    // Adds a control to this screen. Primary ones stay in Ultra-Minimal Mode.
    void registerInteractive(QWidget* w, bool primary = false);

    // The key goes just before Menu, or before the last key
    AACKeyButton* makeMoreKey();
    AACKeyButton* moreKey() const { return m_moreKey; }
    // What Ultra-Minimal Mode hides: every listed control that is not a primary one
    virtual QList<QWidget*> extraWidgets() const;
    // Shows or hides a control that Ultra-Minimal Mode may be hiding too. updateExtras() is next.
    void setWanted(QWidget* control, bool wanted);
    // After controls were added, or what the screen can do without has changed
    void updateExtras();
    void closeMore() { m_moreOpen = false; }

    // Pointing at a control starts dwell, and moving away stops it
    bool eventFilter(QObject* obj, QEvent* event) override;

    // Tells the controller and the layout which screen is open
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

    // Global key handling (F‑keys, Escape, scanning/dwell gating)
    void keyPressEvent(QKeyEvent* e) override;
    bool event(QEvent* ev) override;

    // Keep Qt focus off. AACFocusManager decides where the person is.
    bool focusNextPrevChild(bool next) override;
    void mousePressEvent(QMouseEvent* e) override;
    void focusInEvent(QFocusEvent* e) override;

    AACAccessibilityManager* m_aac = nullptr;
    QString m_title;

private:
    void openForAAC();
    void closeForAAC();
    void toggleMore();

    QPointer<AACAccessibilityManager> m_manager; // may close before the screen does
    QList<QPointer<QWidget>> m_registered;
    QList<QPointer<QWidget>> m_registeredPrimary;
    AACKeyButton* m_moreKey = nullptr;
    QList<QPointer<QWidget>> m_tuckedAway; // hidden by Ultra-Minimal Mode, and by nothing else
    bool m_moreOpen = false;
    bool m_comingBack = false;
};
