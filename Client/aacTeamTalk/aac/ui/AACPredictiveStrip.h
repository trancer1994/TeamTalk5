#pragma once

#include <QWidget>
#include <QTimer>
#include <QList>
#include <QStringList>
#include <vector>
#include <string>

class QLabel;
class AACAccessibilityManager;
class AACTextBar;
class AACKeyButton;

class PredictiveStrip : public QWidget
{
    Q_OBJECT
public:
    explicit PredictiveStrip(QWidget* parent = nullptr);

    void setManager(AACAccessibilityManager* mgr);
    void setTextBar(AACTextBar* tb);
    std::vector<std::string> currentSuggestionList() const;
    void clear();
    void setSemanticContext(const QString& tag);
    void clearSemanticContext();
int m_maxSuggestions = 5;
void setMaxSuggestions(int n);
    QList<QWidget*> interactiveWidgets() const;
    QList<QWidget*> primaryWidgets() const;
    // The "Predictive strip" setting. The strip is hidden when it is off.
    bool isWanted() const;
    // Nothing is suggested while a password is written
    void setPaused(bool paused);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

private:
    bool m_paused = false;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

public slots:
    // The text up to the cursor
    void setContext(const QString& text);
    void setPredictions(const QStringList& words);
    void onCharacterTyped(const QString& ch);

signals:
    void suggestionChosen(const QString& word);
    void suggestionsChanged(); // other words are on the keys now

private slots:
    void debouncedUpdate();

private:
    void updateButtons(const std::vector<std::string>& suggestions);
    void showOrHide();
    void makeKeys();
    void place();
    void choose(AACKeyButton* btn);
    void showWord(AACKeyButton* key, const QString& word, const QString& text);
    void styleKey(AACKeyButton* key);
    bool isDark() const;
    static QString wordOn(const AACKeyButton* key);
void applyAACProperties(AACKeyButton* btn);
void applyConfidenceStyling(AACKeyButton* btn, float conf, float semanticWeight);
void applyAdaptiveSizing(AACKeyButton* btn);

    AACAccessibilityManager* m_mgr = nullptr;
    AACTextBar* m_textBar = nullptr;
    int m_height = 60;
    bool m_placing = false;

    QTimer m_debounceTimer;
    QLabel* m_semanticPreviewLabel = nullptr;
    QString m_currentSemanticTag;
    QString m_pendingContext;
QStringList m_lastSuggestionList;

QStringList m_shownWords;
QList<AACKeyButton*> m_keys;    // made once and used for every suggestion
QList<AACKeyButton*> m_buttons; // the ones with a suggestion on them now
};
