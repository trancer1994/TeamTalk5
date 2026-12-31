#include "AACPredictiveStrip.h"
#include "AAC.h"
#include "AACKeyButton.h"
#include <QLabel>

#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include "AACPagedArea.h"
#include "AACPredictionEngine.h"
#include "AACTextBar.h"

#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QSizePolicy>
#include <QStringList>
#include <QStyle>

PredictiveStrip::PredictiveStrip(QWidget* parent)
    : QWidget(parent)
{
setFocusPolicy(Qt::NoFocus);

    // One line of keys, always as tall, so nothing under a finger or an eye moves while writing
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    hide(); // until it is turned on

m_semanticPreviewLabel = new QLabel(this);
m_semanticPreviewLabel->setVisible(false);
m_semanticPreviewLabel->setStyleSheet(
    "font-size: 20px; padding: 4px;"
);

    m_debounceTimer.setSingleShot(true);
    connect(&m_debounceTimer, &QTimer::timeout,
            this, &PredictiveStrip::debouncedUpdate);
}

void PredictiveStrip::setManager(AACAccessibilityManager* mgr)
{
    m_mgr = mgr;

    if (!m_mgr)
        return;

    // React to AAC global settings, after the stylesheet has changed too
    connect(m_mgr, &AACAccessibilityManager::modesChanged,
            this, &PredictiveStrip::showOrHide, Qt::QueuedConnection);
    connect(m_mgr, &AACAccessibilityManager::highContrastChanged,
            this, &PredictiveStrip::showOrHide, Qt::QueuedConnection);
    connect(m_mgr, &AACAccessibilityManager::predictionEnabledChanged,
            this, &PredictiveStrip::showOrHide);
    showOrHide();
}

// Turned on in the settings, and used by the way of writing chosen in setup
bool PredictiveStrip::isWanted() const
{
    return m_mgr && !m_paused && m_mgr->suggestionsOn();
}

void PredictiveStrip::setPaused(bool paused)
{
    if (m_paused == paused)
        return;
    m_paused = paused;
    m_debounceTimer.stop();
    m_pendingContext.clear();
    showOrHide();
}

void PredictiveStrip::showOrHide()
{
    if (!isWanted()) {
        clear();
        hide();
        return;
    }
    makeKeys();
    for (AACKeyButton* key : std::as_const(m_keys)) {
        applyAACProperties(key);
        styleKey(key);
    }
    show();
    place();
    m_debounceTimer.start(40);
}

void PredictiveStrip::setTextBar(AACTextBar* tb)
{
    m_textBar = tb;
}
std::vector<std::string> PredictiveStrip::currentSuggestionList() const
{
    std::vector<std::string> out;
    out.reserve(m_buttons.size());

    for (AACKeyButton* btn : m_buttons)
        out.push_back(wordOn(btn).toStdString()); // the key itself may only show the start

    return out;
}

QString PredictiveStrip::wordOn(const AACKeyButton* key)
{
    return key->property("aacSuggestion").toString();
}

void PredictiveStrip::setContext(const QString& text)
{
    m_pendingContext = text;
    if (isWanted())
        m_debounceTimer.start(40);
}

void PredictiveStrip::onCharacterTyped(const QString& /*ch*/)
{
    if (!m_textBar)
        return;

    setContext(m_textBar->text());
}

void PredictiveStrip::debouncedUpdate()
{
    if (!isWanted())
        return;

    AACPredictionEngine* engine = m_mgr->predictionEngine();
    if (!engine)
        return;

    // Phrases first, then words (AAC users prefer multi-word suggestions)
    updateButtons(engine->Predict(m_pendingContext.toStdString(), m_maxSuggestions));
}

void PredictiveStrip::setPredictions(const QStringList& words)
{
    std::vector<std::string> suggestions;
    for (const QString& word : words)
        suggestions.push_back(word.toStdString());
    if (isWanted())
        updateButtons(suggestions);
}

void PredictiveStrip::updateButtons(const std::vector<std::string>& suggestions)
{
    QStringList newList;
    for (const auto& s : suggestions)
        newList << QString::fromStdString(s);

    if (newList == m_lastSuggestionList)
        return;

    m_lastSuggestionList = newList;
    place();
}

// The same keys are used again for new words, so AACFocus, a switch or a dwell on one never
// loses its place.
void PredictiveStrip::makeKeys()
{
    while (m_keys.size() < m_maxSuggestions) {
        auto* btn = new AACKeyButton(QString(), m_mgr, this);
        btn->setObjectName(QStringLiteral("prediction_%1").arg(m_keys.size() + 1));
        btn->setDeepWell(true);
        btn->setWordWrap(true);
        btn->hide();
        AAC::setRole(btn, "prediction");
        connect(btn, &AACKeyButton::keyActivated, this, [this, btn]() { choose(btn); });
        m_keys << btn;
    }
}

void PredictiveStrip::choose(AACKeyButton* btn)
{
    const QString word = wordOn(btn);
    if (word.isEmpty())
        return;

    const bool highContrast = m_mgr->highContrastEnabled();
    if (!highContrast) { // aac-highcontrast.qss shows the press in high contrast
        btn->setStyleSheet(btn->styleSheet() + (isDark() ? "AACKeyButton { background-color: #1f5c2e; }"
                                                         : "AACKeyButton { background-color: #d0ffd0; }"));
        // Stops if the key is deleted first
        QTimer::singleShot(120, btn, [this, btn]() { styleKey(btn); });
    }
    if (m_mgr->feedbackEngine())
        m_mgr->feedbackEngine()->hapticMedium();
    // Once, the button may have clicked already
    if (m_mgr->earcons())
        m_mgr->earcons()->activate();

    // The word before the one that is being written
    const QString before = m_pendingContext.left(m_pendingContext.size()
        - AACPredictionEngine::unfinishedWord(m_pendingContext).size());
    const QString previous = AACPredictionEngine::unfinishedWord(before.trimmed());
    const auto shown = currentSuggestionList();

    emit suggestionChosen(word);

    if (AACPredictionEngine* engine = m_mgr->predictionEngine()) {
        engine->reinforceChoice(previous.toStdString(), word.toStdString());
        engine->onUserSelected(previous.toStdString(), word.toStdString(), shown);
        engine->learnUtterance(word);
    }
}

QSize PredictiveStrip::sizeHint() const
{
    return QSize(320, m_height);
}

// Any width will do. The suggestions that there is no room for are left out.
QSize PredictiveStrip::minimumSizeHint() const
{
    return QSize(0, m_height);
}

bool PredictiveStrip::isDark() const
{
    return palette().color(QPalette::Window).lightness() < 128;
}

// The theme changed, here or on the computer
void PredictiveStrip::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        QMetaObject::invokeMethod(this, [this]() {
            for (AACKeyButton* key : std::as_const(m_keys))
                styleKey(key);
        }, Qt::QueuedConnection); // once the change is complete
}

void PredictiveStrip::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    place();
}

// As many suggestions as there is room for, each on a big key with all of its words
void PredictiveStrip::place()
{
    if (m_placing || m_keys.isEmpty())
        return;
    QScopedValueRollback<bool> placing(m_placing, true);

    // What a key needs around its words
    const AACKeyButton* any = m_keys.first();
    const QFontMetrics font = any->fontMetrics();
    const QString now = any->text().isEmpty() ? QStringLiteral("XXXX") : any->text();
    const QSize around = any->sizeHint() - font.size(0, now);
    const int height = qMax(int(AACPagedArea::KeyHeight), font.height() + around.height());
    const int lines = qMax(1, (height - around.height()) / font.lineSpacing());
    if (height != m_height) {
        m_height = height;
        updateGeometry();
    }

    const int gap = 4;
    int left = 0;
    if (!m_semanticPreviewLabel->isHidden())
        left = m_semanticPreviewLabel->sizeHint().width() + gap;
    const int room = width() - left;
    const auto fits = [&](const QString& words, int wide) {
        const QString wrapped = AACKeyButton::wrapWords(words, font, wide - around.width());
        return wrapped.count('\n') < lines && font.size(0, wrapped).width() <= wide - around.width();
    };

    struct Shown { QString word; QString text; int width; };
    QVector<Shown> shown;
    int used = 0;
    for (const QString& word : std::as_const(m_lastSuggestionList)) {
        if (shown.size() == m_keys.size())
            break;
        const int free = room - used;
        int wide = AACPagedArea::KeyHeight;
        while (wide < free && !fits(word, wide))
            wide += 4;
        QString text = word;
        if (wide > free || !fits(word, wide)) {
            if (!shown.isEmpty() || free < AACPagedArea::KeyHeight)
                continue; // a shorter one may still fit
            wide = free;
            // Even the whole line is not enough, so the key shows the start and says all of it
            while (text.contains(' ') && !fits(text + QChar(0x2026), wide))
                text = text.section(' ', 0, -2);
            text = fits(text + QChar(0x2026), wide) ? text + QChar(0x2026)
                : font.elidedText(text, Qt::ElideRight, wide - around.width());
        }
        shown << Shown{word, text, wide};
        used += wide + gap;
    }

    // What is left over makes all of them bigger
    const int more = shown.isEmpty() ? 0 : qMax(0, (room - used + gap) / int(shown.size()));
    int x = left;
    QStringList words;
    m_buttons.clear();
    m_semanticPreviewLabel->setGeometry(QStyle::visualRect(layoutDirection(), rect(), QRect(0, 0, qMax(0, left - gap), height)));
    for (int i = 0; i < m_keys.size(); ++i) {
        AACKeyButton* key = m_keys.at(i);
        if (i >= shown.size()) {
            key->hide();
            key->setProperty("aacSuggestion", QString());
            continue;
        }
        const Shown& one = shown.at(i);
        const int wide = qMin(one.width + more, room);
        key->setGeometry(QStyle::visualRect(layoutDirection(), rect(), QRect(x, 0, wide, height)));
        x += wide + gap;
        showWord(key, one.word, one.text);
        key->show();
        m_buttons << key;
        words << one.word;
    }
    if (words != m_shownWords) {
        m_shownWords = words;
        emit suggestionsChanged();
        if (m_mgr->focusManager())
            m_mgr->focusManager()->controlsChanged();
    }
}

void PredictiveStrip::showWord(AACKeyButton* key, const QString& word, const QString& text)
{
    const bool changed = wordOn(key) != word;
    key->setProperty("aacSuggestion", word);
    const QString name = text == word ? QString() : word;
    if (key->accessibleName() != name)
        key->setAccessibleName(name);
    key->setText(text);
    if (!changed)
        return;

    AACElementMetadata md = m_mgr->registry()->metadata(key);
    const bool isNew = md.label.isEmpty();
    md.label = word;
    m_mgr->registry()->setMetadata(key, md);
    //: %1 is a word that is suggested
    AAC::setElementHelp(key, tr("Prediction: %1").arg(word));

    // Shorter words can be dwelled on for less time
    const int base = m_mgr->modes().dwellTimeMs;
    const auto length = word.length();
    key->setDwellOverrideMs(int(length <= 2 ? base * 0.65 : length <= 4 ? base * 0.75
                                : length <= 7 ? base * 0.85 : base));
    styleKey(key);

    // The person is on this key and it has a new word, so they need to know before they press
    // it. It waits for the word just chosen to be said. A screen reader says it by itself.
    if (!isNew && AACFocusManager::hasFocus(key)
        && !m_mgr->predictionEngine()->isSuspended() && m_mgr->speechEngine())
        m_mgr->speechEngine()->speakValue(word, QString());
}

// Confidence + semantic styling
void PredictiveStrip::styleKey(AACKeyButton* key)
{
    float conf = 0.0f;
    float sem  = 0.0f;
    if (AACPredictionEngine* engine = m_mgr ? m_mgr->predictionEngine() : nullptr) {
        const std::string word = wordOn(key).toStdString();
        conf = std::clamp(engine->confidenceFor(word), 0.0f, 1.0f);
        sem  = std::max(0.0f, engine->semanticWeightForToken(word));
    }
    applyConfidenceStyling(key, conf, sem);
}

QList<QWidget*> PredictiveStrip::interactiveWidgets() const
{
    QList<QWidget*> out;
    for (auto* b : m_buttons)
        out.append(b);
    return out;
}

QList<QWidget*> PredictiveStrip::primaryWidgets() const
{
    return interactiveWidgets();
}
void PredictiveStrip::clear()
{
    m_lastSuggestionList.clear();
    place();
}
void PredictiveStrip::setMaxSuggestions(int n)
{
    m_maxSuggestions = std::max(1, std::min(n, 12)); // clamp 1–12
    while (m_keys.size() > m_maxSuggestions) {
        AACKeyButton* key = m_keys.takeLast();
        key->hide();
        key->deleteLater();
    }
    if (isWanted())
        showOrHide();
}
void PredictiveStrip::applyAACProperties(AACKeyButton* btn)
{
    if (!btn || !m_mgr)
        return;

    btn->setProperty("aacHighContrast", m_mgr->highContrastEnabled());
    btn->setProperty("aacDwellEnabled", m_mgr->dwellEnabled());

    applyAdaptiveSizing(btn);
}

void PredictiveStrip::applyConfidenceStyling(AACKeyButton* btn, float conf, float semanticWeight)
{
    // aac-highcontrast.qss sets every colour in high contrast
    if (m_mgr && m_mgr->highContrastEnabled()) {
        if (!btn->styleSheet().isEmpty())
            btn->setStyleSheet(QString());
        return;
    }

    // Base shade from confidence
    int shade = 232 - static_cast<int>(conf * 24);

    // Darken further if semantically boosted
    if (semanticWeight > 0.0f) {
        float factor = std::min(1.0f, semanticWeight / 3.0f);
        shade -= static_cast<int>(factor * 20);
    }

    if (shade < 180) shade = 180;
    int focusShade = shade - 8;

    // The words are light in the dark theme, so the keys are dark. A likelier word is still
    // further from the background.
    const bool dark = isDark();
    if (dark) {
        shade = 280 - shade; // 48 to 100
        focusShade = shade + 8;
    }

    const QString look = QString(
        "AACKeyButton { "
        "  background-color: rgb(%1, %1, %1); "
        "  border-radius: 12px; "
        "  border: 1px solid %3; "
        "} "
"AACKeyButton:hover { "
"  border: 2px solid %4; "
"} "
"AACKeyButton[aacFocus=\"true\"] { "
"  border: 2px solid %5; "
"  background-color: rgb(%2, %2, %2); "
"} "
    ).arg(shade).arg(focusShade)
     .arg(QLatin1String(dark ? "#8a8a8a" : "#c8c8c8"), QLatin1String(dark ? "#b0b0b0" : "#888"),
          QLatin1String(dark ? "#e0e0e0" : "#555"));
    if (btn->styleSheet() != look)
        btn->setStyleSheet(look);
}

void PredictiveStrip::applyAdaptiveSizing(AACKeyButton* btn)
{
    if (!m_mgr)
        return;

    if (m_mgr->layoutEngine())
        m_mgr->layoutEngine()->scaleInteractiveWidget(btn, m_mgr->modes().largeTargets);
}
void PredictiveStrip::setSemanticContext(const QString& tag)
{
    if (tag.isEmpty()) {
        clearSemanticContext();
        return;
    }
    m_currentSemanticTag = tag;

    // Show a static preview icon or text
    const QString sym = AACPredictionEngine::symbolForSemanticTag(tag);
    m_semanticPreviewLabel->setText(sym.isEmpty() ? AACPredictionEngine::wordsForSemanticTag(tag) : sym);
    m_semanticPreviewLabel->setVisible(true);
    place();
}

void PredictiveStrip::clearSemanticContext()
{
    m_currentSemanticTag.clear();
    m_semanticPreviewLabel->clear();
    m_semanticPreviewLabel->setVisible(false);
    place();
}
