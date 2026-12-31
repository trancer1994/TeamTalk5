#pragma once

#include <QWidget>
#include <QVBoxLayout>
#include <QTabWidget>

#include "AACScreenBase.h"
#include "aac/AACFramework.h"
#include "aac/models/AACMessage.h"

class AACTextBar;
class AACTextField;
class PredictiveStrip;
class AACKeyButton;
class AACMessageBar;
class AACPagedArea;
class QLabel;
class AACMessageHistoryViewer;

class AACMainScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACTextField* messageBox() const;
    explicit AACMainScreen(AACAccessibilityManager* aac,
                           QWidget* parent = nullptr);

    // AACScreenAdapter
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;
    QString contextualHelp() const override;
    QString keyboardHelp() const override;
    QString shortHelp() const override;
    QWidget* predictiveStripContainer() const override;

    // From the history back to the message
    bool goBack() override;

    // Starts or goes on with a message to somebody, or to the channel if there is no name.
    // An unfinished message to somebody else is kept for them.
    void writeTo(int userId, const QString& username);
    // User ids are only good for one connection. After it, people are found by name.
    void forgetUserIds();
    // Shows the keyboard, the symbols or both, as chosen in setup
    void applyTypingMethod();
    // For screen readers, or in the app's own voice without one.
    // Problems are spoken in fatigue mode too.
    void tell(const QString& text, bool problem = false);

public slots:
    void onSemanticContextChanged(const QString& tag);
    void speakMessage();

signals:
void sendToChannelMessage(const AACMessage& msg);
void sendToUserMessage(const AACMessage& msg);
void speakAACMessage(const AACMessage& msg);
    void clearRequested();
    void doneRequested();
    void backRequested();
    void keyboardRequested();
    void symbolGridRequested();
    void recorderRequested();
    void wholeMessageChanged();
    // The message or the cursor changed. The AAC keyboard needs both, for Backspace among others.
    void cursorContextChanged(int position, const QString& text);

private slots:
    void onDone();
    void onTextChanged(const QString& text);
    void onSuggestionChosen(const QString& word);
    void onCursorMoved(int pos);

public slots:
    // What the AAC keyboard does to the message. The main window calls these.
    void onCharacterTyped(const QString& text);
    // Adds a symbol's word to the end of the message, with a space before it
    void appendWord(const QString& word);
    // Puts a symbol in the symbol message bar, or straight in the message when that is not used
    void addSymbol(const QString& word);
    // Symbols still in the bar go into the message, such as before it is sent.
    // With a space after them when more is going to be written.
    void useWaitingSymbols(bool writingOn = false);
    // The last symbol in the bar, or else the last word of the message
    void deleteLastSymbol();
    // The message so far, with the symbols that are still in the bar
    QString wholeMessage() const;
    // Sends the message, or says that it is empty
    void onEnterPressed();
    // The whole message has gone, so the box can be cleared
    void messageSent();
    // A message did not arrive. It goes back in the box, or is kept until the box is
    // empty and for the same person. It is never lost, mixed up or sent to anybody else.
    void messageReturned(const AACMessage& msg);
    // A prediction chosen on the AAC keyboard: the message with it in, and then what to say
    void replaceMessage(const QString& text, int cursor);
    void sayPrediction(const QString& word);
    void tellCursorContext();
    void onBackspace();
    void onSpace();
    void onDoubleSpace();
    void onClear();
    void onDeleteWord();
    void onClearSentence();
    void onUndo();
    void onMoveCursorLeft();
    void onMoveCursorRight();
    void onMoveCursorWordLeft();
    void onMoveCursorWordRight();
    void onSelectLeft();
    void onSelectRight();
    void onSelectWordLeft();
    void onSelectWordRight();

private:
    void clearMessage();
    void putSymbolsBefore(const QString& typed);
    static QString joined(const QString& message, const QString& more);
    bool showKeptMessage();
    bool isForRecipient(const AACMessage& msg) const;
    void showRecipient();
    static QString nameFor(const AACMessage& msg);
    QList<AACMessage> m_keptMessages;
    AACMessage m_keptShown; // the last of them that went back in the box
    // Who the message in the box is for. Without a name, it is for the channel.
    int m_toUserId = 0;
    QString m_toUsername;
AACMessage buildAACMessageForSend() const;
    AACAccessibilityManager* m_aac = nullptr;
AACKeyButton* m_keyboardButton = nullptr;
AACKeyButton* m_symbolsButton = nullptr;
AACKeyButton* m_sendChannelBtn = nullptr;
AACKeyButton* m_sendPrivateBtn = nullptr;
AACKeyButton* m_speakBtn = nullptr;
AACKeyButton* m_historyButton = nullptr;
AACKeyButton* m_recorderButton = nullptr;
AACMessageHistoryViewer* m_historyViewer = nullptr;

QLabel* m_semanticLabel = nullptr;
QLabel* m_cursorSemanticLabel = nullptr;
    QVBoxLayout* m_outerLayout = nullptr;
    AACKeyButton* m_menuButton = nullptr;
    AACKeyButton* m_backButton = nullptr;
    AACPagedArea* m_area = nullptr;      // the Compose tab
    QVBoxLayout* m_rootLayout = nullptr; // the column in it
QTabWidget* m_tabs = nullptr;

    AACTextBar*        m_textBar        = nullptr;
    AACMessageBar*     m_messageBar     = nullptr; // collects symbols for the text bar
    PredictiveStrip*   m_predictiveStrip = nullptr;
    int m_lengthBefore = 0; // of the message, before the last change
QString currentTokenAtCursor() const;
};
