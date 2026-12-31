#pragma once

#include <QListWidget>

class AACAccessibilityManager;

// A quick view of the last messages. It is one stop for AACFocus: Up, Down, Home and End
// move through the messages. Choosing it goes to the message before, so switches,
// dwell and eye gaze can read them all too. Message history keeps every message.
class AACMessageLog : public QListWidget
{
    Q_OBJECT
public:
    explicit AACMessageLog(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    void addMessage(const QString& shown, const QString& spoken);

    Q_INVOKABLE void choose();
    Q_INVOKABLE void setHighlighted(bool on);

signals:
    // It has AAC focus
    void focused();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    static constexpr int LastMessages = 20;

    void goTo(int row);
    void showCurrent(bool changeName = true);
    void say(const QString& text);

    AACAccessibilityManager* m_aac = nullptr;
};
