#include "AACPredictionEngine.h"
#include "AACFramework.h"
#include "AACKeyboardLanguages.h"

#include <QRegularExpression>
#include <QFile>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cctype>
#include <limits>
#include <cmath>

AACPredictionEngine::AACPredictionEngine(AACAccessibilityManager* mgr,
                                         QObject* parent)
    : QObject(parent)
    , m_mgr(mgr)
{
    loadDefaultSemanticPhrases();
}

// -------------------------
// Semantic helpers
// -------------------------

bool AACPredictionEngine::semanticActive() const
{
    if (m_currentSemanticTag.isEmpty())
        return false;

    int age = m_recencyCounter - m_semanticSetTick;
    return age >= 0 && age <= m_semanticDecayWindow;
}

void AACPredictionEngine::decaySemanticIfNeeded() const
{
    if (!semanticActive()) {
        // semantic context expired; tag remains but stops contributing
        return;
    }
}

float AACPredictionEngine::semanticWeightFor(const std::string& candidate) const
{
    if (!semanticActive())
        return 0.0f;

    float score = 0.0f;

    // Strong boost for last symbol word
    if (!m_lastSymbolWord.empty() && candidate == m_lastSymbolWord)
        score += 2.5f;

    // Boost words that appear in symbol phrases for current tag
    auto it = m_symbolPhrases.find(m_currentSemanticTag.toLower().toStdString());
    if (it != m_symbolPhrases.end()) {
        const QString wanted = QString::fromStdString(candidate);
        for (const auto& phrase : it->second) {
            const QString qPhrase = QString::fromStdString(phrase);
            for (QStringView p : QStringView(qPhrase).split(' ')) {
                if (p.compare(wanted, Qt::CaseInsensitive) == 0) {
                    score += 1.0f;
                    break;
                }
            }
        }
    }

    // Light boost for category presence
    if (!m_currentCategory.isEmpty())
        score += 0.3f;

    // Category blending (emotion + social, needs + emotion, etc.)
    const QString cat = m_currentCategory.toLower();
    if (cat == "emotion" || cat == "social")
        score += 0.2f;
    else if (cat == "needs")
        score += 0.15f;

    // Decay with age
    int age = m_recencyCounter - m_semanticSetTick;
    if (age > 0) {
        float factor = std::max(0.2f, 1.0f - (age / float(m_semanticDecayWindow * 2)));
        score *= factor;
    }

    return score;
}

float AACPredictionEngine::semanticWeightForToken(const std::string& token) const
{
    return semanticWeightFor(QString::fromStdString(token).toLower().toStdString());
}

// -------------------------
// Tokenization helpers (2,3)
// -------------------------

QString AACPredictionEngine::normalizePunctuation(const QString& text) const
{
    QString cleaned = text;
    cleaned.replace(".", " . ");
    cleaned.replace("!", " ! ");
    cleaned.replace("?", " ? ");
    if (const QChar question = AACKeyboardLanguages::letters().question; question != u'?')
        cleaned.replace(question, QStringLiteral(" ? "));
    cleaned.replace(",", " , "); // for afterComma context
    cleaned.replace(QChar(u'،'), QStringLiteral(" , "));
    return cleaned;
}

std::vector<std::string> AACPredictionEngine::tokenize(const QString& text) const
{
    QString cleaned = normalizePunctuation(text);

    QStringList parts = cleaned.split(QRegularExpression("\\s+"),
                                      Qt::SkipEmptyParts);

    std::vector<std::string> out;
    out.reserve(parts.size());
    for (const auto& p : parts)
        out.push_back(p.toLower().toStdString());

    return out;
}

// -------------------------
// Stage 2 + 7 + 8 + 10: learning
// -------------------------

void AACPredictionEngine::learnUtterance(const QString& text)
{
    auto tokens = tokenize(text);
    if (tokens.empty())
        return;
    if (m_mgr && !m_mgr->suggestionsOn()) {
        inferSemanticFromUtterance(text); // symbols still follow what is said
        return;
    }
    noteWriting(text);

    // Unigrams + word seen counts (Stage 2 + 10)
    for (const auto& w : tokens) {
        ++m_unigram[w];
        m_cachedTotalUnigrams = -1; // invalidate cache

        int& seen = m_wordSeenCount[w];
        ++seen;
        // Stage 10: add to custom dictionary on second occurrence
        if (seen == 2)
            m_customWords.insert(w);
    }

    // Bigrams (Stage 2)
    for (size_t i = 1; i < tokens.size(); ++i) {
        const std::string& prev = tokens[i - 1];
        const std::string& next = tokens[i];
        ++m_bigram[prev][next];
    }

    // Trigrams (Stage 8)
    if (tokens.size() >= 3) {
        for (size_t i = 2; i < tokens.size(); ++i) {
            const std::string& w1 = tokens[i - 2];
            const std::string& w2 = tokens[i - 1];
            const std::string& w3 = tokens[i];
            ++m_trigram[w1][w2][w3];
        }
    }

    // Stage 7: phrase memory
    const QString trimmed = text.simplified();
    if (!trimmed.isEmpty()) {
        std::string key = trimmed.toLower().toStdString();
        auto& entry = m_phrases[key];
        entry.phrase = trimmed.toStdString();
        entry.count += 1;
        entry.recencyTick = ++m_recencyCounter;
    }

    // Symbol → next-word bigram seeding
    if (semanticActive() && !m_lastSymbolWord.empty() && !tokens.empty()) {
        const std::string& firstWord = tokens.front();
        ++m_bigram[m_lastSymbolWord][firstWord];
        m_sessionBigramBoost[m_lastSymbolWord][firstWord] += 1.0f;
    }

    // Symbol → next-phrase reinforcement + per-user semantic phrase learning
    if (semanticActive() && trimmed.contains(' ')) {
        std::string tagKey = m_currentSemanticTag.toStdString();
        auto& vec = m_symbolPhrases[tagKey];

        bool exists = std::any_of(vec.begin(), vec.end(), [&trimmed](const std::string& phrase) {
            return QString::fromStdString(phrase).compare(trimmed, Qt::CaseInsensitive) == 0;
        });
        if (!exists)
            vec.push_back(trimmed.toStdString());
    }

    // Reverse semantic mapping from utterance
    inferSemanticFromUtterance(text);
    emit learned();
}

// -------------------------
// Stage 5: vocabulary boosting
// -------------------------

void AACPredictionEngine::boostToken(const QString& token)
{
    noteWriting(token);
    std::string w = token.trimmed().toLower().toStdString();
    if (w.empty())
        return;

    m_unigram[w] += 10;
    m_vocabularyBoost[w] += 10;
    m_cachedTotalUnigrams = -1;
}

// -------------------------
// Stage 11: fuzzy matching
// -------------------------

int AACPredictionEngine::fuzzyDistance(const std::string& a,
                                       const std::string& b) const
{
    int mismatches = 0;
    size_t len = std::min(a.size(), b.size());
    for (size_t i = 0; i < len; ++i) {
        if (a[i] != b[i])
            ++mismatches;
    }
    mismatches += static_cast<int>(std::max(a.size(), b.size()) - len);
    return mismatches;
}

bool AACPredictionEngine::fuzzyCloseEnough(const std::string& typed,
                                           const std::string& candidate) const
{
    // Two letters could be nearly anything
    if (typed.size() < 4)
        return false;
    int d = fuzzyDistance(typed, candidate);
    return d <= 2;
}

// -------------------------
// Semantic API
// -------------------------

void AACPredictionEngine::setSemanticContext(const QString& tagOrWord)
{
    const QString tag = semanticTagForToken(tagOrWord);
    m_semanticSetTick = m_recencyCounter;
    if (tag == m_currentSemanticTag)
        return;
    m_currentSemanticTag = tag;

    // Category + last-symbol-word mapping
    if (tag.isEmpty()) {
        m_currentCategory.clear();
        m_lastSymbolWord.clear();
    } else if (tag.startsWith("emotion_")) {
        setCurrentCategory("emotion");
        setLastSymbolWord(tag.mid(QString("emotion_").length()));
    } else if (tag.startsWith("need_")) {
        setCurrentCategory("needs");
        setLastSymbolWord(tag.mid(QString("need_").length()));
    } else if (tag.startsWith("social_")) {
        setCurrentCategory("social");
        setLastSymbolWord(tag.mid(QString("social_").length()));
    } else if (tag == "yes" || tag == "no") {
        setCurrentCategory("response");
        setLastSymbolWord(tag);
    } else if (tag == "question") {
        setCurrentCategory("question");
        setLastSymbolWord("question");
    } else {
        // Fallback: treat tag itself as last symbol word
        setLastSymbolWord(tag);
    }

    emit semanticContextChanged(m_currentSemanticTag);
}

// What a symbol or a word means, or nothing if it is only a word
QString AACPredictionEngine::semanticTagForToken(const QString& token) const
{
    const QString symbol = semanticTagForSymbol(token.trimmed());
    if (!symbol.isEmpty())
        return symbol;

    QString word = token.trimmed().toLower();
    while (!word.isEmpty() && word.back().isPunct())
        word.chop(1);
    word.replace(' ', '_');
    if (word.isEmpty())
        return QString();

    const auto known = [this](const QString& tag) {
        return !symbolForSemanticTag(tag).isEmpty() || m_symbolPhrases.count(tag.toStdString()) > 0;
    };
    if (known(word))
        return word;
    for (const char* group : {"emotion_", "need_", "social_"}) {
        if (known(group + word))
            return group + word;
    }
    return QString();
}

QString AACPredictionEngine::semanticTagForSymbol(const QString& item)
{
    if (item == "🙂") return "emotion_happy";
    if (item == "😢") return "emotion_sad";
    if (item == "😡") return "emotion_angry";
    if (item == "😱") return "emotion_scared";

    if (item == "👍") return "yes";
    if (item == "👎") return "no";
    if (item == "❤️") return "love";
    if (item == "❓") return "question";

    if (item == "💧") return "need_water";
    if (item == "🍽️") return "need_food";
    if (item == "🛏️") return "need_rest";
    if (item == "🆘") return "need_help";

    if (item == "👋") return "hello";
    if (item == "🙏") return "please";
    if (item == "🙇") return "sorry";
    if (item == "🤝") return "thank_you";

    return QString();
}

QString AACPredictionEngine::symbolForSemanticTag(const QString& tag)
{
    const QString t = tag.toLower();

    if (t == "emotion_happy")  return "🙂";
    if (t == "emotion_sad")    return "😢";
    if (t == "emotion_angry")  return "😡";
    if (t == "emotion_scared") return "😱";

    if (t == "yes")      return "👍";
    if (t == "no")       return "👎";
    if (t == "love")     return "❤️";
    if (t == "question") return "❓";

    if (t == "need_water") return "💧";
    if (t == "need_food")  return "🍽️";
    if (t == "need_rest")  return "🛏️";
    if (t == "need_help")  return "🆘";

    if (t == "hello")      return "👋";
    if (t == "please")     return "🙏";
    if (t == "sorry")      return "🙇";
    if (t == "thank_you")  return "🤝";

    return QString();
}

// "need_help" is for the app. People get "help".
QString AACPredictionEngine::wordsForSemanticTag(const QString& tag)
{
    QString words = tag;
    for (const char* group : {"emotion_", "need_", "social_"}) {
        if (words.startsWith(QLatin1String(group)))
            words.remove(0, int(qstrlen(group)));
    }
    return words.replace('_', ' ');
}

QString AACPredictionEngine::meaningInWords(const QString& tag)
{
    static const QHash<QString, const char*> words = {
        { "emotion_happy",  QT_TRANSLATE_NOOP("AACPredictionEngine", "happy") },
        { "emotion_sad",    QT_TRANSLATE_NOOP("AACPredictionEngine", "sad") },
        { "emotion_angry",  QT_TRANSLATE_NOOP("AACPredictionEngine", "angry") },
        { "emotion_scared", QT_TRANSLATE_NOOP("AACPredictionEngine", "scared") },
        { "yes",            QT_TRANSLATE_NOOP("AACPredictionEngine", "yes") },
        { "no",             QT_TRANSLATE_NOOP("AACPredictionEngine", "no") },
        { "love",           QT_TRANSLATE_NOOP("AACPredictionEngine", "love") },
        { "question",       QT_TRANSLATE_NOOP("AACPredictionEngine", "question") },
        { "need_water",     QT_TRANSLATE_NOOP("AACPredictionEngine", "need a drink") },
        { "need_food",      QT_TRANSLATE_NOOP("AACPredictionEngine", "need food") },
        { "need_rest",      QT_TRANSLATE_NOOP("AACPredictionEngine", "need rest") },
        { "need_help",      QT_TRANSLATE_NOOP("AACPredictionEngine", "need help") },
        { "hello",          QT_TRANSLATE_NOOP("AACPredictionEngine", "hello") },
        { "please",         QT_TRANSLATE_NOOP("AACPredictionEngine", "please") },
        { "sorry",          QT_TRANSLATE_NOOP("AACPredictionEngine", "sorry") },
        { "thank_you",      QT_TRANSLATE_NOOP("AACPredictionEngine", "thank you") }
    };
    if (const char* known = words.value(tag, nullptr))
        return tr(known);
    return tag == QLatin1String("system") ? QString() : wordsForSemanticTag(tag); // "system" says nothing useful
}

void AACPredictionEngine::registerSymbolPhrases(const QString& tag,
                                                const QStringList& phrases)
{
    if (tag.isEmpty() || phrases.isEmpty())
        return;

    std::string key = tag.trimmed().toLower().toStdString();
    auto& vec = m_symbolPhrases[key];
    vec.clear();
    vec.reserve(phrases.size());

    for (const QString& p : phrases) {
        const QString trimmed = p.simplified();
        if (!trimmed.isEmpty()) {
            vec.push_back(trimmed.toStdString()); // as it is written, such as "I am happy"
            m_starterPhrases.insert(trimmed.toStdString());
            noteWriting(trimmed);
        }
    }
}

// Only whole words count, or "know" would mean "no"
static QString wordsOnly(const QString& text)
{
    QString words = text.toLower();
    for (QChar& c : words) {
        if (c.isPunct() && c != '\'' && c != QChar(0x2019))
            c = ' ';
    }
    return ' ' + words.simplified() + ' ';
}

void AACPredictionEngine::inferSemanticFromUtterance(const QString& text)
{
    const QString words = wordsOnly(text);
    std::string found;
    qsizetype longest = 0;
    for (const auto& kv : m_symbolPhrases) {
        for (const auto& phrase : kv.second) {
            const QString wanted = wordsOnly(QString::fromStdString(phrase));
            if (wanted.size() > 2 && words.contains(wanted)
                && (wanted.size() > longest || (wanted.size() == longest && kv.first < found))) {
                longest = wanted.size();
                found = kv.first;
            }
        }
    }
    if (!found.empty())
        setSemanticContext(QString::fromStdString(found));
}

// Starter semantic phrase-bank
void AACPredictionEngine::loadDefaultSemanticPhrases()
{
    // Emotion
    registerSymbolPhrases("emotion_happy", {
        QObject::tr("I am happy"),
        QObject::tr("This is good"),
        QObject::tr("I like this"),
        QObject::tr("That makes me smile")
    });

    registerSymbolPhrases("emotion_sad", {
        QObject::tr("I feel sad"),
        QObject::tr("This is hard"),
        QObject::tr("I am upset"),
        QObject::tr("I want comfort")
    });

    registerSymbolPhrases("emotion_angry", {
        QObject::tr("I am angry"),
        QObject::tr("I do not like this"),
        QObject::tr("Please stop"),
        QObject::tr("This is not okay")
    });

    registerSymbolPhrases("emotion_scared", {
        QObject::tr("I am scared"),
        QObject::tr("I feel unsafe"),
        QObject::tr("Stay with me"),
        QObject::tr("Please help me feel safe")
    });

    // Needs
    registerSymbolPhrases("need_water", {
        QObject::tr("I am thirsty"),
        QObject::tr("I need a drink"),
        QObject::tr("Can I have some water?")
    });

    registerSymbolPhrases("need_food", {
        QObject::tr("I am hungry"),
        QObject::tr("I need food"),
        QObject::tr("Can we eat now?")
    });

    registerSymbolPhrases("need_rest", {
        QObject::tr("I am tired"),
        QObject::tr("I need to rest"),
        QObject::tr("Can I lie down?")
    });

    registerSymbolPhrases("need_help", {
        QObject::tr("I need help"),
        QObject::tr("Please help me"),
        QObject::tr("Something is wrong")
    });

    // Social / conversation
    registerSymbolPhrases("hello", {
        QObject::tr("Hello"),
        //: A friendly greeting, less formal than "Hello"
        QObject::tr("Hi"),
        QObject::tr("Good to see you")
    });

    registerSymbolPhrases("please", {
        QObject::tr("Please"),
        QObject::tr("Could you please"),
        QObject::tr("I would like")
    });

    registerSymbolPhrases("sorry", {
        QObject::tr("I am sorry"),
        QObject::tr("I did not mean to"),
        QObject::tr("Please forgive me")
    });

    registerSymbolPhrases("thank_you", {
        QObject::tr("Thank you"),
        QObject::tr("Thanks a lot"),
        QObject::tr("I appreciate that")
    });

    registerSymbolPhrases("yes", {
        QObject::tr("Yes"),
        QObject::tr("That is okay"),
        QObject::tr("I agree")
    });

    registerSymbolPhrases("no", {
        QObject::tr("No"),
        QObject::tr("I do not want that"),
        QObject::tr("That is not okay")
    });

    registerSymbolPhrases("question", {
        QObject::tr("I have a question"),
        QObject::tr("Can I ask something?"),
        QObject::tr("I do not understand")
    });
}

// -------------------------
// Stage 7: phrase suggestions (recency + frequency + semantic)
// -------------------------

std::vector<std::string> AACPredictionEngine::phraseSuggestions(const std::string& prefix,
                                                                int maxSuggestions) const
{
    std::vector<std::string> out;
    if (maxSuggestions <= 0)
        return out;

    // A phrase goes on from the start of the sentence being written
    const QString text = QString::fromStdString(prefix);
    qsizetype start = text.size();
    while (start > 0 && text.at(start - 1) != u'\n' && !AACKeyboardLanguages::endsSentence(text.at(start - 1)))
        --start;
    while (start < text.size() && text.at(start).isSpace())
        ++start;
    const QString sentence = text.mid(start);

    // After a symbol, or a word on its own that means the same, all of its phrases can come next
    const QString token = text.trimmed().section(QRegularExpression("\\s+"), -1);
    const bool afterSymbol = semanticActive()
        && (sentence.isEmpty() || (semanticTagForToken(token) == m_currentSemanticTag
            && (!semanticTagForSymbol(token).isEmpty() || sentence.trimmed() == token)));
    if (sentence.isEmpty() && !afterSymbol)
        return out;

    const auto goesOn = [&sentence](const QString& phrase) {
        return !sentence.isEmpty() && phrase.size() > sentence.trimmed().size()
            && phrase.startsWith(sentence, Qt::CaseInsensitive);
    };

    struct Scored {
        std::string phrase;
        int score;
    };

    std::vector<Scored> candidates;

    // Phrase memory. Single words come from the word predictions.
    for (const auto& kv : m_phrases) {
        const auto& entry = kv.second;
        if (entry.phrase.find(' ') == std::string::npos || !goesOn(QString::fromStdString(entry.phrase)))
            continue;
        candidates.push_back({ entry.phrase, entry.count * 10 + entry.recencyTick });
    }

    // Symbol phrase bank (semantic)
    if (semanticActive()) {
        auto it = m_symbolPhrases.find(m_currentSemanticTag.toStdString());
        if (it != m_symbolPhrases.end()) {
            for (const auto& phrase : it->second) {
                // Somebody who writes in another language has no use for the English ones
                if (!AACKeyboardLanguages::chosen().isEnglish() && m_starterPhrases.count(phrase))
                    continue;
                if (afterSymbol || goesOn(QString::fromStdString(phrase)))
                    candidates.push_back({ phrase, 1000 });
            }
        }
    }

    std::stable_sort(candidates.begin(), candidates.end(),
              [](const Scored& a, const Scored& b) {
                  return a.score > b.score;
              });

    for (const auto& c : candidates) {
        const QString phrase = QString::fromStdString(c.phrase);
        if (std::any_of(out.begin(), out.end(), [&phrase](const std::string& other) {
                return QString::fromStdString(other).compare(phrase, Qt::CaseInsensitive) == 0; }))
            continue;
        out.push_back(c.phrase);
        if ((int)out.size() >= maxSuggestions)
            break;
    }

    return out;
}

// -------------------------
// What is being written
// -------------------------

static bool isWordChar(QChar c)
{
    return c.isLetterOrNumber() || c.isMark() || c == AACHalfSpace || c == '\'' || c == QChar(0x2019) || c == '-';
}

// The word at the end that may not be finished, or nothing after a space or full stop
QString AACPredictionEngine::unfinishedWord(const QString& text)
{
    qsizetype start = text.size();
    while (start > 0 && isWordChar(text.at(start - 1)))
        --start;
    while (start < text.size() && !text.at(start).isLetterOrNumber())
        ++start; // an opening quote is not part of the word
    return text.mid(start);
}

void AACPredictionEngine::placeFor(const QString& text, int cursor, const QString& chosen,
                                   int* start, int* end)
{
    cursor = qBound(0, cursor, int(text.size()));
    const QString before = text.left(cursor);
    const int word = cursor - int(unfinishedWord(before).size());
    *start = word;
    *end = cursor;
    if (word < cursor) {
        while (*end < text.size() && isWordChar(text.at(*end)))
            ++*end;
    }
    // "I feel" is part of "I feel sad", so it must not be there twice
    for (int from = qMax(0, cursor - int(chosen.size())); from < word; ++from) {
        if ((from == 0 || !isWordChar(text.at(from - 1)))
            && chosen.startsWith(before.mid(from), Qt::CaseInsensitive)) {
            *start = from;
            break;
        }
    }
}

// Remembers words that have capitals in the middle of a sentence, such as names and "I"
void AACPredictionEngine::noteWriting(const QString& text)
{
    const QString cleaned = normalizePunctuation(text);
    const QStringList words = cleaned.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (text == text.toUpper())
        return; // everything has capitals, so they mean nothing
    for (int i = 1; i < words.size(); ++i) {
        const QString& word = words.at(i);
        if (QStringLiteral(".!?").contains(words.at(i - 1)))
            continue;
        const std::string key = word.toLower().toStdString();
        if (word.toLower() != word)
            m_written[key] = word.toStdString();
        else
            m_written.erase(key);
    }
}

// -------------------------
// Stage 17: build context
// -------------------------

AACPredictionEngine::Context
AACPredictionEngine::buildContext(const QStringList& parts) const
{
    Context ctx;

    if (parts.isEmpty()) {
        ctx.sentenceStart = true;
        return ctx;
    }

    QString last = parts.last();
    if (last == "." || last == "!" || last == "?") {
        ctx.sentenceStart = true;
    } else {
        ctx.lastWord = last.toLower().toStdString();
    }

    if (parts.size() >= 2) {
        QString prev = parts[parts.size() - 2];
        ctx.prevWord = prev.toLower().toStdString();
        if (prev == ",")
            ctx.afterComma = true;
        if (prev == "?")
            ctx.afterQuestion = true;
    }

    return ctx;
}

// -------------------------
// Stage 12+17+18+14: scoring helper
// -------------------------

float AACPredictionEngine::scoreCandidate(const Context& ctx,
                                          const std::string& candidate) const
{
    float score = 0.0f;

    // Unigram weight
    auto itU = m_unigram.find(candidate);
    if (itU != m_unigram.end())
        score += itU->second * 1.0f;

    // Bigram weight (lastWord -> candidate)
    if (!ctx.lastWord.empty()) {
        auto itB = m_bigram.find(ctx.lastWord);
        if (itB != m_bigram.end()) {
            auto it2 = itB->second.find(candidate);
            if (it2 != itB->second.end())
                score += it2->second * 2.0f;
        }
    }

    // Trigram weight (prevWord, lastWord -> candidate)
    if (!ctx.prevWord.empty() && !ctx.lastWord.empty()) {
        auto it1 = m_trigram.find(ctx.prevWord);
        if (it1 != m_trigram.end()) {
            auto it2 = it1->second.find(ctx.lastWord);
            if (it2 != it1->second.end()) {
                auto it3 = it2->second.find(candidate);
                if (it3 != it2->second.end())
                    score += it3->second * 3.0f;
            }
        }
    }

    // Session boosts (Stage 15)
    auto itSB = m_sessionBoost.find(candidate);
    if (itSB != m_sessionBoost.end())
        score += itSB->second;

    if (!ctx.lastWord.empty()) {
        auto itSBB = m_sessionBigramBoost.find(ctx.lastWord);
        if (itSBB != m_sessionBigramBoost.end()) {
            auto it2 = itSBB->second.find(candidate);
            if (it2 != itSBB->second.end())
                score += it2->second;
        }
    }

    // Stage 18: AAC category weighting
    if (!m_currentCategory.isEmpty()) {
        auto itP = m_phrases.find(m_currentCategory.toLower().toStdString());
        if (itP != m_phrases.end()) {
            score += 0.5f;
        }
    }

    // Stage 18: last symbol word weighting
    if (!m_lastSymbolWord.empty() && candidate == m_lastSymbolWord) {
        score += 2.0f;
    }

    // Semantic weighting (symbol + category blending)
    score += semanticWeightFor(candidate);

    // Punctuation context: after question, boost "yes/no"
    if (ctx.afterQuestion) {
        if (candidate == "yes" || candidate == "no")
            score += 1.5f;
    }

    // Stage 14: negative reinforcement penalty
    auto negIt = m_negativeCount.find(candidate);
    if (negIt != m_negativeCount.end()) {
        float penalty = m_penaltyCfg.globalPenaltyFactor * negIt->second;
        score -= penalty;
    }

    return score;
}

// -------------------------
// Stage 2,3,7,8,9,10,11,12,17,18,19: prediction
// -------------------------

std::vector<std::string> AACPredictionEngine::Predict(const std::string& prefix,
                                                      int maxSuggestions) const
{
    std::vector<std::string> result;
    if (maxSuggestions <= 0)
        return result;

    // Stage 19: freeze
    if (m_predictionsFrozen && !m_lastStable.empty())
        return m_lastStable;

    // Semantic decay
    decaySemanticIfNeeded();

    // Punctuation-aware context: the word being written, and the words before it
    const QString text = QString::fromStdString(prefix);
    const QString typed = unfinishedWord(text);
    const QString before = text.left(text.size() - typed.size());
    const std::string partial = typed.toLower().toStdString();

    const QStringList parts = normalizePunctuation(before).split(QRegularExpression("\\s+"),
                                                                 Qt::SkipEmptyParts);
    Context ctx = buildContext(parts);
    for (qsizetype i = before.size(); i > 0 && before.at(i - 1).isSpace(); --i) {
        if (before.at(i - 1) == '\n')
            ctx.sentenceStart = true;
    }

    const auto addTo = [&result, maxSuggestions](const std::string& words) {
        const QString wanted = QString::fromStdString(words);
        const bool there = std::any_of(result.begin(), result.end(), [&wanted](const std::string& other) {
            return QString::fromStdString(other).compare(wanted, Qt::CaseInsensitive) == 0;
        });
        if (!there && (int)result.size() < maxSuggestions)
            result.push_back(words);
    };
    // While a word is being written, only words that go on from it
    const auto fits = [&partial](const std::string& word) {
        if (word.size() <= partial.size() || word.compare(0, partial.size(), partial) != 0)
            return false;
        const QString letters = QString::fromStdString(word);
        return std::any_of(letters.begin(), letters.end(), [](QChar c) { return !c.isPunct() && !c.isSpace(); });
    };
    // The likeliest first, and always in the same order when they are as likely
    const auto addBest = [&](const std::unordered_map<std::string, int>& words, bool scored) {
        struct Candidate { float score; int count; std::string word; };
        std::vector<Candidate> candidates;
        for (const auto& kv : words) {
            if (fits(kv.first))
                candidates.push_back({ scored ? scoreCandidate(ctx, kv.first) : 0.0f, kv.second, kv.first });
        }
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            if (a.score != b.score)
                return a.score > b.score;
            return a.count != b.count ? a.count > b.count : a.word < b.word;
        });
        for (const auto& c : candidates) {
            if ((int)result.size() >= maxSuggestions)
                break;
            addTo(c.word);
        }
    };

    // Stage 7: phrase-level suggestions (includes symbol phrases). Phrases first, because
    // several words for one press is less work, but they leave room for words.
    const auto phrases = phraseSuggestions(prefix, maxSuggestions);
    const size_t phrasesFirst = size_t(maxSuggestions + 1) / 2;
    for (size_t i = 0; i < phrases.size() && i < phrasesFirst; ++i)
        addTo(phrases[i]);

    // Stage 8: Trigram context
    if (!ctx.prevWord.empty() && !ctx.lastWord.empty()) {
        auto it1 = m_trigram.find(ctx.prevWord);
        if (it1 != m_trigram.end()) {
            auto it2 = it1->second.find(ctx.lastWord);
            if (it2 != it1->second.end())
                addBest(it2->second, false);
        }
    }

    // 1) Bigram context
    if (!ctx.lastWord.empty()) {
        auto itBig = m_bigram.find(ctx.lastWord);
        if (itBig != m_bigram.end())
            addBest(itBig->second, false);
    }

    // 2) Fill with top unigrams (scored)
    if ((int)result.size() < maxSuggestions && AACKeyboardLanguages::chosen().isEnglish()) {
        addBest(m_unigram, true);
    } else if ((int)result.size() < maxSuggestions) {
        // The vocabulary is in English, so in another language only words that somebody has written
        std::unordered_map<std::string, int> written = m_unigram;
        for (const auto& kv : m_vocabularyBoost) {
            const auto word = written.find(kv.first);
            if (word != written.end() && (word->second -= kv.second) <= 0)
                written.erase(word);
        }
        addBest(written, true);
    }

    // 3) Personal dictionary + fuzzy matching, for a word with a mistake in it
    if (!partial.empty() && (int)result.size() < maxSuggestions) {
        std::vector<std::string> close;
        for (const auto& w : m_customWords) {
            if (w != partial && fuzzyCloseEnough(partial, w))
                close.push_back(w);
        }
        std::sort(close.begin(), close.end());
        for (const auto& w : close)
            addTo(w);
    }

    // The phrases there was no room for earlier
    for (const auto& phrase : phrases)
        addTo(phrase);

    // Stage 9: Capitalize at sentence start, and where the person did
    const bool capital = ctx.sentenceStart || (!typed.isEmpty() && typed.at(0).isUpper());
    for (auto& s : result) {
        const auto written = m_written.find(s);
        QString shown = QString::fromStdString(written != m_written.end() ? written->second : s);
        if (capital && !shown.isEmpty())
            shown[0] = AACKeyboardLanguages::letters().capital(shown.at(0));
        s = shown.toStdString();
    }

    // Stage 19: stability layer. A word being written needs the words that go on from it.
    if (partial.empty() && !semanticActive() && !m_lastStable.empty()) {
        int overlap = 0;
        for (const auto& s : result) {
            if (std::find(m_lastStable.begin(), m_lastStable.end(), s) != m_lastStable.end())
                ++overlap;
        }
        float overlapRatio = 0.0f;
        int denom = std::max((int)result.size(), (int)m_lastStable.size());
        if (denom > 0)
            overlapRatio = static_cast<float>(overlap) / static_cast<float>(denom);

        if (overlapRatio >= m_stabilityThreshold) {
            return m_lastStable;
        }
    }

    if (!result.empty())
        m_lastTopPrediction = result.front();
    m_lastStable = result;
    return result;
}

// -------------------------
// Moving around
// -------------------------

// Words that change under AACFocus are not said over the name of a screen, or over help
void AACPredictionEngine::suspendForNavigation()
{
    m_navigating.start();
}

bool AACPredictionEngine::isSuspended() const
{
    return m_navigating.isValid() && m_navigating.elapsed() < 1500;
}

// -------------------------
// Stage 12: confidence API
// -------------------------

static std::string lowered(const std::string& word)
{
    return QString::fromStdString(word).trimmed().toLower().toStdString();
}

float AACPredictionEngine::confidenceFor(const std::string& token) const
{
    if (token.empty())
        return 0.0f;

    auto it = m_unigram.find(lowered(token));
    if (it == m_unigram.end())
        return 0.0f;

    if (m_cachedTotalUnigrams < 0) {
        int total = 0;
        for (const auto& kv : m_unigram)
            total += kv.second;
        m_cachedTotalUnigrams = std::max(total, 1);
    }

    float freq = static_cast<float>(it->second) /
                 static_cast<float>(m_cachedTotalUnigrams);

    if (freq > 0.2f) freq = 0.2f;
    return freq / 0.2f;
}

// -------------------------
// Stage 13: positive reinforcement
// -------------------------

void AACPredictionEngine::reinforceChoice(const std::string& before,
                                          const std::string& shownWord)
{
    const std::string prev = lowered(before);
    const std::string chosen = lowered(shownWord);
    if (chosen.empty() || chosen.find(' ') != std::string::npos) // phrases have their own memory
        return;

    m_unigram[chosen] += 3;
    m_cachedTotalUnigrams = -1;

    if (!prev.empty())
        m_bigram[prev][chosen] += 5;

    m_sessionBoost[chosen] += 1.0f;
    if (!prev.empty())
        m_sessionBigramBoost[prev][chosen] += 1.5f;

    ++m_recencyCounter;
    emit learned();
}

// -------------------------
// Stage 14: negative reinforcement
// -------------------------

void AACPredictionEngine::applyPenalty(const std::string& token, float basePenalty)
{
    int inc = static_cast<int>(std::ceil(basePenalty));
    int& count = m_negativeCount[lowered(token)];
    count = std::min(count + inc, 50);
}

void AACPredictionEngine::penalizeIgnored(const std::string& prev,
                                          const std::vector<std::string>& shown,
                                          const std::string& actualTyped)
{
    Q_UNUSED(prev);

    if (actualTyped.empty())
        return;

    bool actualWasShown = std::any_of(shown.begin(), shown.end(), [&actualTyped](const std::string& s) {
        return lowered(s) == lowered(actualTyped);
    });

    if (!actualWasShown) {
        for (const auto& s : shown)
            applyPenalty(s, 1.0f);
    }
}

void AACPredictionEngine::onUserSelected(const std::string& before,
                                         const std::string& shownWord,
                                         const std::vector<std::string>& shown)
{
    bool wasShown =
        std::find(shown.begin(), shown.end(), shownWord) != shown.end();
    const std::string prev = lowered(before);
    const std::string chosen = lowered(shownWord);

    if (wasShown) {
        m_positiveCount[chosen] += 1;

        m_sessionBoost[chosen] += 0.3f;
        if (!prev.empty())
            m_sessionBigramBoost[prev][chosen] += 0.3f;

        auto it = m_negativeCount.find(chosen);
        if (it != m_negativeCount.end() && it->second > 0)
            it->second -= 1;
    }
}

void AACPredictionEngine::onUserDeletedAutocompleted(const std::string& token)
{
    applyPenalty(token, 2.0f);
}

void AACPredictionEngine::onPredictionBarShown()
{
    m_predictionBarVisible = true;
    m_predictionBarShown = std::chrono::steady_clock::now();
}

void AACPredictionEngine::tick()
{
    if (!m_predictionBarVisible)
        return;

    auto now = std::chrono::steady_clock::now();
    auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now - m_predictionBarShown).count();

    if (elapsedMs >= m_ignoreThresholdMs) {

        if (!m_lastTopPrediction.empty())
            applyPenalty(m_lastTopPrediction, 1.0f);

        for (auto& kv : m_negativeCount) {
            kv.second = static_cast<int>(
                std::floor(kv.second * m_penaltyCfg.decayFactor));
        }

        m_predictionBarVisible = false;
    }
}

// -------------------------
// Stage 20: dwell reinforcement
// -------------------------

void AACPredictionEngine::reinforceDwellChoice(const std::string& prev,
                                               const std::string& chosen)
{
    m_positiveCount[chosen] += 2;
    m_sessionBoost[chosen]  += 0.6f;

    if (!prev.empty())
        m_sessionBigramBoost[prev][chosen] += 0.6f;

    auto it = m_negativeCount.find(chosen);
    if (it != m_negativeCount.end() && it->second > 0) {
        it->second -= 2;
        if (it->second < 0)
            it->second = 0;
    }
}

// -------------------------
// Stage 18: AAC context hooks
// -------------------------

void AACPredictionEngine::setCurrentCategory(const QString& category)
{
    m_currentCategory = category;
}

void AACPredictionEngine::setLastSymbolWord(const QString& word)
{
    m_lastSymbolWord = word.trimmed().toLower().toStdString();
}

// -------------------------
// Stage 19: freeze control
// -------------------------

void AACPredictionEngine::freezePredictions()
{
    m_predictionsFrozen = true;
}

void AACPredictionEngine::unfreezePredictions()
{
    m_predictionsFrozen = false;
}

// -------------------------
// Stage 4: persistence
// -------------------------

bool AACPredictionEngine::saveToFile(const QString& path) const
{
    // The old file stays until the new one is complete
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // it is what somebody has said

    // Tabs, because symbols and phrases can have spaces
    QTextStream out(&f);
    const auto text = [](const std::string& s) { return QString::fromStdString(s); };

    // Unigrams
    out << "UNIGRAM\n";
    for (const auto& kv : m_unigram) {
        // The vocabulary is boosted again whenever it changes, so that is not kept
        const auto boost = m_vocabularyBoost.find(kv.first);
        const int count = kv.second - (boost == m_vocabularyBoost.end() ? 0 : boost->second);
        if (count > 0)
            out << text(kv.first) << '\t' << count << '\n';
    }

    // Bigrams
    out << "BIGRAM\n";
    for (const auto& pkv : m_bigram) {
        for (const auto& nkv : pkv.second)
            out << text(pkv.first) << '\t' << text(nkv.first) << '\t' << nkv.second << '\n';
    }

    // Trigrams
    out << "TRIGRAM\n";
    for (const auto& w1kv : m_trigram) {
        for (const auto& w2kv : w1kv.second) {
            for (const auto& w3kv : w2kv.second)
                out << text(w1kv.first) << '\t' << text(w2kv.first) << '\t'
                    << text(w3kv.first) << '\t' << w3kv.second << '\n';
        }
    }

    // Phrases
    out << "PHRASE\n";
    for (const auto& kv : m_phrases) {
        const auto& e = kv.second;
        out << text(e.phrase) << '\t' << e.count << '\t' << e.recencyTick << '\n';
    }

    // Personal dictionary, and words on their way into it
    out << "CUSTOM\n";
    for (const auto& kv : m_wordSeenCount)
        out << text(kv.first) << '\t' << kv.second << '\n';

    // Words that have capitals, such as names
    out << "WRITTEN\n";
    for (const auto& kv : m_written)
        out << text(kv.first) << '\t' << text(kv.second) << '\n';

    // Semantic symbol phrases (per-user)
    out << "SYMBOL\n";
    for (const auto& kv : m_symbolPhrases) {
        for (const auto& phrase : kv.second)
            out << text(kv.first) << '\t' << text(phrase) << '\n';
    }

    out.flush();
    return out.status() == QTextStream::Ok && f.commit();
}

bool AACPredictionEngine::loadFromFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;

    m_unigram.clear();
    m_bigram.clear();
    m_trigram.clear();
    m_phrases.clear();
    m_customWords.clear();
    m_wordSeenCount.clear();
    m_recencyCounter = 0;
    m_cachedTotalUnigrams = -1;
    m_sessionBoost.clear();
    m_sessionBigramBoost.clear();
    m_lastStable.clear();
    m_predictionsFrozen = false;
    m_currentCategory.clear();
    m_lastSymbolWord.clear();
    m_negativeCount.clear();
    m_positiveCount.clear();
    m_lastTopPrediction.clear();
    m_currentSemanticTag.clear();
    m_semanticSetTick = 0;
    m_symbolPhrases.clear();
    m_written.clear();
    m_vocabularyBoost.clear();
    loadDefaultSemanticPhrases(); // what was learned is added to these

    QTextStream in(&f);
    QString section;

    while (!in.atEnd()) {
        const QString line = in.readLine();
        const QStringList parts = line.split('\t');
        if (parts.size() == 1) {
            section = line;
            continue;
        }

        std::vector<std::string> words;
        for (const QString& part : parts)
            words.push_back(part.toStdString());
        if (words[0].empty())
            continue;

        if (section == "SYMBOL") {
            auto& vec = m_symbolPhrases[words[0]];
            if (!words[1].empty() && std::find(vec.begin(), vec.end(), words[1]) == vec.end())
                vec.push_back(words[1]);
            continue;
        }
        if (section == "WRITTEN") {
            if (!words[1].empty())
                m_written[words[0]] = words[1];
            continue;
        }

        // The others end with a number
        bool isNumber = false;
        const int number = parts.last().toInt(&isNumber);
        if (!isNumber || number < 0)
            continue;

        if (section == "UNIGRAM" && parts.size() == 2) {
            m_unigram[words[0]] = number;
        } else if (section == "BIGRAM" && parts.size() == 3) {
            m_bigram[words[0]][words[1]] = number;
        } else if (section == "TRIGRAM" && parts.size() == 4) {
            m_trigram[words[0]][words[1]][words[2]] = number;
        } else if (section == "PHRASE" && parts.size() == 3) {
            PhraseEntry e;
            e.phrase = words[0];
            e.count = parts[1].toInt();
            e.recencyTick = number;
            m_phrases[parts[0].toLower().toStdString()] = e;
            m_recencyCounter = std::max(m_recencyCounter, number);
        } else if (section == "CUSTOM" && parts.size() == 2) {
            m_wordSeenCount[words[0]] = number;
            if (number >= 2)
                m_customWords.insert(words[0]);
        }
    }

    return true;
}
