#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVector>
#include <QWidget>
#include <functional>

class QEvent;
class QKeyEvent;
class AACTextField;

// The one AAC focus for the whole app. It replaces Qt focus completely:
// no control ever has Qt focus, and only this class decides where the person is.
// Keyboard, switches, dwell and eye gaze all end up in the same few actions.
//
// A container with the property "aacList" set to true is a list. Up, Down, Home and End
// stay inside it. Tab, and Control with Home or End, leave it. If it is set to "rows",
// End goes to the first control of the last row, such as a person and not their volume.
//
// A container with the property "aacRow" set to true is one row, however it is arranged on
// the display, such as a message and its keys. Left and Right go through it, and Up and
// Down go to the next one.
//
// The app's own pop-ups and dialogs are followed automatically while they are open.
class AACFocusManager : public QObject
{
    Q_OBJECT
public:
    using Rows = QVector<QVector<QWidget*>>;

    explicit AACFocusManager(QObject* parent = nullptr);

    // The main window. It receives every key press and all dictated text.
    void setWindow(QWidget* window);

    // Gives a screen or panel its controls, in order. Call it again when they change.
    void setControls(QWidget* root, const Rows& rows);
    // The same, for a screen whose controls come and go. It is asked before every move.
    void setControls(QWidget* root, std::function<Rows()> source);
    // Arranges controls into rows by where they are on the screen.
    static Rows rowsFor(const QList<QWidget*>& controls);
    // Every control inside a screen, for screens that do not list their own.
    static QList<QWidget*> controlsIn(QWidget* root);

    // Call this after a screen has changed its controls. If the current one has gone,
    // focus moves to the nearest one left.
    void controlsChanged();

    // Shows AAC focus on a screen: the control last used there, or the first one.
    void enterScreen(QWidget* screen);
    // The next visit to this screen starts at its first control, with no panel open.
    void forgetScreen(QWidget* screen);
    // The screen about to be entered starts at this control, not the one last used there.
    // Call it after setControls() and before enterScreen().
    void startAt(QWidget* screen, QWidget* control);

    // A panel keeps focus inside it until it closes. Focus then goes back to where it was.
    void openPanel(QWidget* panel, const Rows& rows);
    void closePanel();
    bool isPanelOpen() const;

    QWidget* current() const;
    void focusOn(QWidget* control);
    // True if the control is on the current screen or panel and can be used now.
    bool canFocus(QWidget* control);
    // A key is being held, to see whether it is a long press
    bool isHolding() const { return m_holding; }
    bool isAtLast(); // would next() go back to the first control?

    void next();
    void previous();
    void up();
    void down();
    void left();
    void right();
    // The first and last control on the screen.
    void first();
    void last();
    void choose();
    void cancel();
    // Presses a button in the one way every kind of input uses.
    static void press(QWidget* button);

    // Tells the screen reader something that is not a change of focus.
    void announce(const QString& message);
    // A screen reader only hears a window that the person is in
    bool canAnnounce() const;
    // Says what was just typed, pasted or dictated, or deleted. Never call these for passwords.
    void announceTyped(const QString& text);
    void announceDeleted(const QString& text);
    // The words for a piece of text. A space, capital or full stop on its own gets a name.
    static QString spokenText(const QString& text);
    static QString spokenCharacter(const QString& text); // for passwords

    // Switch boxes type keys. This takes the ones that are switches, before anything else does.
    std::function<bool(QKeyEvent*)> switchHandler;
    // Some send mouse clicks instead. This sees everything the mouse does, before any control does,
    // and also when a key is let go.
    std::function<bool(QObject* window, QEvent*)> clickHandler;

    // Lets the current screen take what is typed on a real keyboard, before it is used for moving.
    // It gets shortcuts such as Control+V too, and leaves those that it does not use.
    std::function<bool(QKeyEvent*)> textHandler;
    // The text box that dictation goes to when the person is not on one, or nothing. The keys of
    // the AAC keyboard write in a box on another screen.
    std::function<AACTextField*()> textTarget;

    // While a control is being chosen: was it with Enter or Space on a real keyboard? Learned
    // switches, scanning, dwell, sip and puff, touch and the mouse are not.
    bool isChosenByKeyboard() const { return m_byKeyboard; }

    // True if this control has AAC focus and the window is active.
    static bool hasFocus(const QWidget* control);

signals:
    void focusChanged(QWidget* control);
    // The person has arrived at a control, or come back to the window it is in.
    // Sent just before focusChanged, so its name can be said before its help.
    void controlReached(QWidget* control);
    void wrapped();
    // Somebody chose a text box with a switch, dwell, or sip and puff. A real keyboard writes in
    // the box instead, so it never comes here.
    void writingRequested(QWidget* textBox);
    void cancelRequested();
    // Dictation, an emoji or a letter built from several keys has gone in a text box
    void textWritten();

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    struct Layer {
        QPointer<QWidget> root;
        QVector<QVector<QPointer<QWidget>>> rows;
        std::function<Rows()> source;
        QPointer<QWidget> current;
        int index = 0;
    };

    Layer* top();
    const Layer* top() const;
    static bool usable(const Layer& layer, const QWidget* control);
    static QVector<QWidget*> flat(const Layer& layer);
    static void setRows(Layer& layer, const Rows& rows);
    static bool position(const Layer& layer, int& row, int& column);
    void moveTo(QWidget* control);
    void moveBy(int step);
    void moveRow(int step, const QWidget* inside = nullptr);
    void moveToEnd(bool last, const QWidget* inside);
    static QWidget* listAround(QWidget* control);
    static QWidget* rowAround(QWidget* control);
    void moveColumn(int step);
    void repair();
    void refresh();
    void tellScreenReader();
    void sayWhereWeAre();
    static void showFocus(QWidget* control, bool on);
    static AACTextField* textBox(QWidget* control);
    void finishWriting();
    bool passToControl(QKeyEvent* event);
    bool passTextInput(QEvent* event);
    bool handleKey(QKeyEvent* event);

    // A pop-up or dialog of ours, and the screen to go back to when it closes.
    struct OpenWindow {
        QPointer<QWidget> window;
        QPointer<QWidget> screenBehind;
    };
    QWidget* activeWindow() const;
    void windowOpened(QWidget* window);
    void windowClosed(QWidget* window);
    QVector<OpenWindow> m_windows;

    // Enter or Space being held on a button with a long press
    void stopHolding(const char* how);
    QPointer<QWidget> m_holding;
    int m_holdKey = 0;
    bool m_byKeyboard = false;
    int m_chosenKey = 0; // Enter or Space, from choosing a control until it is let go
    QPointer<AACTextField> m_writingTo; // where dictation goes now

    QPointer<QWidget> m_window;
    bool m_passing = false;
    QPointer<QWidget> m_screen;
    QHash<QWidget*, QVector<Layer>> m_layers;
};
