#pragma once

#include <QChar>
#include <QCoreApplication>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

// What the AAC keyboard needs to know to write in one language. The accents that every language
// shares are in AACKeyboardScreen. A language only says which of them it uses most, and adds the
// ones that are missing there.
struct AACKeyboardLanguage
{
    QString code;                 // such as "sv"
    QString name;
    QStringList rows;             // one letter for each key
    QHash<QChar, QString> own;    // its own versions of a letter, which come first
    QString sample;               // on the key that brings these letters. Empty for English letters.
    bool capitals = true;
    bool fromRight = false;       // the writing starts on the right. The keys stay where they are.
    bool dottedCapitalI = false;  // i becomes İ, and ı becomes I
    QChar comma = u',';
    QChar semicolon = u';';
    QChar question = u'?';

    bool isEnglish() const { return code == QLatin1String("en"); }
    bool ownAlphabet() const { return !sample.isEmpty(); }
    // In its rows, or one of its own versions
    bool has(QChar letter) const;
    QChar capital(QChar letter) const;
};

// Which language is written now. It is the same for the whole app, because the keyboard, the text
// boxes, the suggestions and the names of letters all have to agree.
class AACKeyboardLanguages
{
    Q_DECLARE_TR_FUNCTIONS(AACKeyboardLanguages)
public:
    // By name, for the settings
    static const QVector<AACKeyboardLanguage>& all();
    // English for a computer in a language that has no letters here yet
    static const AACKeyboardLanguage& ofComputer();
    // Empty means the same as the computer
    static void choose(const QString& code);
    static const AACKeyboardLanguage& chosen();

    // Somebody who writes in another alphabet needs English letters too, such as for addresses
    static void useEnglishLetters(bool on);
    static bool englishLetters();
    // The letters on the keyboard now
    static const AACKeyboardLanguage& letters();

    static bool isPunctuation(QChar c); // the marks that come straight after a word
    static bool endsSentence(QChar c);
    static QString sentenceEnds(); // all of them

    // How to say a letter or mark, or empty if there is no name for it here. A voice that speaks the
    // language says its letters best by itself, and any other may say nothing at all.
    static QString spokenName(QChar c);
    static void setVoiceSpeaksIt(bool speaks);
};

// Writes nothing that can be seen. Persian has it inside words.
inline constexpr QChar AACHalfSpace(0x200C);
