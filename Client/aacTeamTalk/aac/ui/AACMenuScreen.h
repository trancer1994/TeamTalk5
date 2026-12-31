#pragma once

#include "AACScreenBase.h"

class AACKeyButton;
class AACPagedArea;
class QVBoxLayout;

// Help, the settings, finding servers and stopping the voice, for people who have no function
// keys. The Menu key on the main screens opens it.
class AACMenuScreen : public AACScreenBase
{
    Q_OBJECT
public:
    enum class Place { AACSettings, SpeechSettings, AppSettings, FindServers };

    AACMenuScreen(bool canFindServers, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    // For a screen that has it just before its last key
    static AACKeyButton* menuKey(AACScreenBase* screen, AACAccessibilityManager* aac);

    bool goBack() override { return close(); }
    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }
    QLayout* rootLayout() const override;

signals:
    void helpRequested();
    void placeChosen(AACMenuScreen::Place place);

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    // One below the other. When they do not all fit, such as on a sideways phone, two or three
    // go beside each other, and never get less tall.
    void arrangeKeys();
    void putBeside(int howMany);

    const bool m_canFindServers;
    AACPagedArea* m_area = nullptr;
    QVBoxLayout* m_rows = nullptr;
    QList<AACKeyButton*> m_keys;
};

// One page of help, and the pages that can be opened from it
struct AACHelpPage
{
    QString about; // what it is about, for the title
    QString help;
    QString key = {}; // the name of the key that opens it
    QList<AACHelpPage> more = {};
};

// The help of Shift+F12, shown as well as spoken, for people who can't hear it or have no
// function keys. What real keys do is on a page of its own.
class AACHelpScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACHelpScreen(const AACHelpPage& page, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { return close(); }
    QString contextualHelp() const override { return m_help; }
    QString screenLevelHelp() const override { return m_help; }
    QLayout* rootLayout() const override; // so that Large targets enlarges the words

signals:
    void pageChosen(const AACHelpPage& page);

protected:
    void showEvent(QShowEvent* event) override;

private:
    const QString m_help;
    AACPagedArea* m_area = nullptr;
    bool m_opened = false;
};
