#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QSet>
#include <QElapsedTimer>

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <chrono>

class AACAccessibilityManager;

class AACPredictionEngine : public QObject
{
    Q_OBJECT
public:
    explicit AACPredictionEngine(AACAccessibilityManager* mgr,
                                 QObject* parent = nullptr);

    // Learning (Stages 1–2, 5, 7, 8, 10)
    void learnUtterance(const QString& text);
    void boostToken(const QString& token);

    // Prediction (Stages 1–20 core prediction path). The prefix is the text up to the cursor:
    // words and phrases that go on from it, or the next word after a space.
    std::vector<std::string> Predict(const std::string& prefix,
                                     int maxSuggestions) const;

    // Stage 12: confidence API for UI
    float confidenceFor(const std::string& token) const;

    // Stage 13: positive reinforcement (chosen prediction)
    void reinforceChoice(const std::string& prev,
                         const std::string& chosen);

    // Stage 14: negative reinforcement
    void penalizeIgnored(const std::string& prev,
                         const std::vector<std::string>& shown,
                         const std::string& actualTyped);
    void onUserSelected(const std::string& prev,
                        const std::string& chosen,
                        const std::vector<std::string>& shown);
    void onUserDeletedAutocompleted(const std::string& token);
    void onPredictionBarShown();
    void tick(); // call periodically for ignore‑timeout

    // Stage 20: dwell reinforcement (same as click, but stronger in future)
    void reinforceDwellChoice(const std::string& prev,
                              const std::string& chosen);

    // Stage 4: persistence
    bool saveToFile(const QString& path) const;
    bool loadFromFile(const QString& path);

    // Stage 18: AAC context hooks (to be wired from AACFramework)
    void setCurrentCategory(const QString& category);
    void setLastSymbolWord(const QString& word);

    // Stage 19: stability / freeze control (optional external use)
    void freezePredictions();
    void unfreezePredictions();

    // Semantic API (symbol / grid / AAC)
    // A tag such as "need_help", or a word or symbol that means the same. Anything else ends it.
    void setSemanticContext(const QString& tagOrWord);
    QString semanticTagForToken(const QString& token) const;
    static QString semanticTagForSymbol(const QString& item);
    static QString symbolForSemanticTag(const QString& tag);
    static QString wordsForSemanticTag(const QString& tag);
    // What a message means, such as "need help", for keys and lists. Empty if there is nothing to say.
    static QString meaningInWords(const QString& tag);
    void registerSymbolPhrases(const QString& tag,
                               const QStringList& phrases);

    QString currentSemanticTag() const { return m_currentSemanticTag; }

    // The part of the text that a chosen suggestion takes the place of
    static void placeFor(const QString& text, int cursor, const QString& chosen, int* start, int* end);
    static QString unfinishedWord(const QString& text);

    // Changing suggestions are quiet for a moment after moving to a screen or asking for help
    void suspendForNavigation();
    bool isSuspended() const;

    // For UI styling: how strongly a token is semantically boosted
    float semanticWeightForToken(const std::string& token) const;

private:
    // Context struct for Stage 17 (multi-word + punctuation context)
    struct Context {
        std::string lastWord;    // w_{-1}
        std::string prevWord;    // w_{-2}
        bool sentenceStart = false;
        bool afterComma = false;
        bool afterQuestion = false;
    };

    // Helpers
    QString normalizePunctuation(const QString& text) const;
    std::vector<std::string> tokenize(const QString& text) const;

    int fuzzyDistance(const std::string& a,
                      const std::string& b) const;
    bool fuzzyCloseEnough(const std::string& typed,
                          const std::string& candidate) const;

    std::vector<std::string> phraseSuggestions(const std::string& prefix,
                                               int maxSuggestions) const;

    // Stage 17: build context from prefix
    Context buildContext(const QStringList& parts) const;

    // Stage 12+17+18+14: scoring helper
    float scoreCandidate(const Context& ctx,
                         const std::string& candidate) const;

    // Stage 14: internal penalty helper
    void applyPenalty(const std::string& token, float basePenalty);

    // Semantic helpers
    bool  semanticActive() const;
    void  decaySemanticIfNeeded() const;
    float semanticWeightFor(const std::string& candidate) const;
    void  inferSemanticFromUtterance(const QString& text);
    void  loadDefaultSemanticPhrases();
    void  noteWriting(const QString& text);

signals:
    void semanticContextChanged(const QString& tag);
    void learned(); // there is something new to keep

private:
    AACAccessibilityManager* m_mgr = nullptr;

    // Stage 2: unigrams, bigrams
    std::unordered_map<std::string, int> m_unigram;
    std::unordered_map<std::string, int> m_vocabularyBoost; // the part of it that nobody has said
    std::unordered_map<std::string,
        std::unordered_map<std::string, int>> m_bigram;

    // Stage 8: trigrams
    std::unordered_map<std::string,
        std::unordered_map<std::string,
            std::unordered_map<std::string, int>>> m_trigram;

    // Stage 7: phrase memory
    struct PhraseEntry {
        std::string phrase;
        int count = 0;
        int recencyTick = 0;
    };
    std::unordered_map<std::string, PhraseEntry> m_phrases;
    int m_recencyCounter = 0;

    // Stage 10: personal dictionary
    QSet<std::string> m_customWords;
    std::unordered_map<std::string, int> m_wordSeenCount;
    std::unordered_map<std::string, std::string> m_written; // words that have capitals
    QElapsedTimer m_navigating;

    // Stage 12: cached total for confidence
    mutable int m_cachedTotalUnigrams = -1;

    // Stage 15: session boosts
    std::unordered_map<std::string, float> m_sessionBoost;
    std::unordered_map<std::string,
        std::unordered_map<std::string, float>> m_sessionBigramBoost;

    // Stage 18: AAC context
    QString      m_currentCategory;    // e.g. "emotion", "social"
    std::string  m_lastSymbolWord;     // last symbol's associated word (if any)

    // Stage 19: stability
    mutable std::vector<std::string> m_lastStable;
    bool   m_predictionsFrozen   = false;
    float  m_stabilityThreshold  = 0.7f;  // overlap threshold for hysteresis

    // Stage 14: negative reinforcement state
    struct PenaltyConfig {
        float globalPenaltyFactor = 0.2f;
        float decayFactor         = 0.95f;
        std::unordered_map<std::string, float> categoryPenalty;
    };

    PenaltyConfig m_penaltyCfg;
    std::unordered_map<std::string, int> m_positiveCount;
    std::unordered_map<std::string, int> m_negativeCount;

    bool m_predictionBarVisible = false;
    std::chrono::steady_clock::time_point m_predictionBarShown;
    int  m_ignoreThresholdMs = 2000;
    mutable std::string m_lastTopPrediction;

    // Semantic context
    QString m_currentSemanticTag;
    mutable int m_semanticSetTick = 0;
    int m_semanticDecayWindow = 50; // ticks of recencyCounter

    // tag -> phrases (per-user + starter pack)
    std::unordered_map<std::string, std::vector<std::string>> m_symbolPhrases;
    std::unordered_set<std::string> m_starterPhrases; // the ones the app came with, in English
};
