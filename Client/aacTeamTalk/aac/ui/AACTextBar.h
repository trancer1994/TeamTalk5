#pragma once

#include <QWidget>
#include <QPointer>

class QLabel;

class AACAccessibilityManager;
class AACSpeechEngine;
class AACMessageHistory;
class AACTextField;
class AACToggle;
class AACKeyButton;

class AACTextBar : public QWidget {
    Q_OBJECT
public:
    explicit AACTextBar(AACAccessibilityManager* mgr, QWidget* parent = nullptr);

    QString text() const;
    void setText(const QString& t);

public:
    void insertCharacter(QChar ch);
    void insertText(const QString& text);
    void insertSpace();
    void replaceSpaceWithFullStop();
    void backspace();
    void deleteLastWord();
    bool deleteSentence();
    void appendWord(const QString& word);

    // The box itself does all of these
    AACTextField* field() const { return m_edit; }
    int cursorPosition() const;
    void setCursorPosition(int pos);
    void moveCursorLeft();
    void moveCursorRight();
    void moveCursorWordLeft();
    void moveCursorWordRight();
    void extendSelectionLeft();
    void extendSelectionRight();
    void extendSelectionWordLeft();
    void extendSelectionWordRight();
    void setSemanticTag(const QString& tag);
    void updateCursorBreadcrumb(const QString& token, const QString& tag);

signals:
    void cursorMoved(int position);
    void textChanged(const QString& text);
    void textEdited(const QString& text);
    void enterPressed();
    void speakRequested(const QString& text);
    void stopRequested();

private slots:
    void onSpeak();
    void onStop();
    void onTyped(const QString& text);

private:
    void buildUi();
    void connectSignals();
    QLabel* m_cursorBreadcrumb = nullptr;

    AACAccessibilityManager* m_mgr = nullptr;
    AACSpeechEngine* m_speech = nullptr;
    AACMessageHistory* m_history = nullptr;
AACTextField* m_edit = nullptr;
QString lastWord() const;
AACToggle* m_sayAsTypeToggle = nullptr;
AACKeyButton* m_speakBtn = nullptr;
AACKeyButton* m_stopBtn = nullptr;
};
