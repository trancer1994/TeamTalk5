#include "AACMenuScreen.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"

#include <QLabel>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

AACMenuScreen::AACMenuScreen(bool canFindServers, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_canFindServers(canFindServers)
{
    setScreenTitle(tr("Menu"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(aac, this);
    outer->addWidget(m_area);
    m_rows = new QVBoxLayout;
    m_area->column()->addLayout(m_rows);
    m_area->column()->addStretch();

    const auto addKey = [this, aac](const QString& name, const QString& description) {
        auto* key = new AACKeyButton(name, aac, this);
        key->setAccessibleDescription(description);
        registerInteractive(key, true);
        m_keys << key;
        return key;
    };
    const auto addPlace = [this, addKey](const QString& name, const QString& description, Place place) {
        connect(addKey(name, description), &AACKeyButton::keyActivated,
                this, [this, place]() { emit placeChosen(place); });
    };

    connect(addKey(tr("Help with this screen"), tr("Says and shows what you can do on the screen you came from.")),
            &AACKeyButton::keyActivated, this, &AACMenuScreen::helpRequested);
    addPlace(tr("AAC settings"), tr("Switches, scanning, dwell, keys, colours and sounds."), Place::AACSettings);
    addPlace(tr("Speech settings"), tr("The voice, how fast it is, and where it is heard."), Place::SpeechSettings);
    addPlace(tr("App settings"), tr("Settings for the app itself."), Place::AppSettings);
    if (m_canFindServers)
        addPlace(tr("Find servers"), tr("Finds another server to connect to."), Place::FindServers);

    connect(addKey(tr("Stop speaking"), tr("Stops what is being said, and the messages that wait to be read out.")),
            &AACKeyButton::keyActivated, this, [this]() {
        if (m_aac->speechEngine())
            m_aac->speechEngine()->stopMessages();
        close(); // back to what they were doing
    });

    // Back is last on every screen
    connect(addKey(tr("Back"), QString()), &AACKeyButton::keyActivated, this, &QWidget::close);
    putBeside(1);
}

QLayout* AACMenuScreen::rootLayout() const
{
    return m_area->column();
}

void AACMenuScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    arrangeKeys(); // now that Large targets has made them as big as they will be
}

void AACMenuScreen::changeEvent(QEvent* event)
{
    AACScreenBase::changeEvent(event);
    // High contrast was turned on or off here. Waits until every key has its new size.
    if (event->type() == QEvent::StyleChange && isVisible())
        QMetaObject::invokeMethod(this, &AACMenuScreen::arrangeKeys, Qt::QueuedConnection);
}

void AACMenuScreen::resizeEvent(QResizeEvent* event)
{
    AACScreenBase::resizeEvent(event);
    arrangeKeys();
}

void AACMenuScreen::putBeside(int howMany)
{
    while (QLayoutItem* row = m_rows->takeAt(0))
        delete row; // the keys stay
    const int spacing = m_area->column()->spacing();
    m_rows->setSpacing(spacing);
    QHBoxLayout* row = nullptr;
    for (int i = 0; i < m_keys.size(); ++i) {
        if (i % howMany == 0) {
            row = new QHBoxLayout;
            row->setSpacing(spacing);
            m_rows->addLayout(row);
        }
        row->addWidget(m_keys.at(i), 1);
    }
    m_area->arrange();
}

void AACMenuScreen::arrangeKeys()
{
    if (!isVisible())
        return;
    int best = 1;
    int fewest = 0;
    for (int beside = 1; beside <= 3; ++beside) {
        putBeside(beside);
        const bool wordsFit = std::all_of(m_keys.cbegin(), m_keys.cend(), [](const AACKeyButton* key) {
            return key->width() >= key->minimumSizeHint().width();
        });
        if (beside > 1 && !wordsFit)
            break;
        if (beside == 1 || m_area->parts() < fewest) {
            best = beside;
            fewest = m_area->parts();
        }
        if (fewest == 1)
            break;
    }
    putBeside(best);
    if (m_aac->focusManager())
        m_aac->focusManager()->controlsChanged(); // they stay on the same key
}

AACKeyButton* AACMenuScreen::menuKey(AACScreenBase* screen, AACAccessibilityManager* aac)
{
    auto* key = new AACKeyButton(tr("Menu"), aac, screen);
    key->setAccessibleDescription(tr("Help and settings."));
    connect(key, &AACKeyButton::keyActivated, screen, &AACScreenBase::menuRequested);
    return key;
}

QString AACMenuScreen::contextualHelp() const
{
    return tr("Menu. Choose Help with this screen to hear and read about the screen you came from. "
              "Choose AAC settings, Speech settings or App settings to change how the app works.") + QLatin1Char(' ')
        + (m_canFindServers ? tr("Choose Find servers to look for another server.") + QLatin1Char(' ') : QString())
        + tr("Choose Stop speaking to stop a message being read out, and those that are waiting.") + QLatin1Char(' ')
        + tr("Choose Back, or press Escape, to go back.");
}

AACHelpScreen::AACHelpScreen(const AACHelpPage& page, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_help(page.help)
{
    setScreenTitle(page.about.isEmpty() ? tr("Help") : /*: %1 is the name of the screen that the help is about */ tr("Help: %1").arg(page.about));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(aac, this);
    outer->addWidget(m_area);

    // One sentence each, so that none is cut in two where a screenful ends
    static const QRegularExpression betweenSentences(QStringLiteral("(?<=[.!?])\\s+"));
    const QStringList sentences = m_help.split(betweenSentences, Qt::SkipEmptyParts);
    for (const QString& sentence : sentences) {
        auto* label = new QLabel(this);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        QFont font = label->font();
        font.setPointSizeF(15); // in points, so that Large targets can enlarge it
        label->setFont(font);
        label->setText(sentence);
        m_area->column()->addWidget(label);
    }

    for (const AACHelpPage& other : page.more) {
        auto* key = new AACKeyButton(other.key, aac, this);
        connect(key, &AACKeyButton::keyActivated, this, [this, other]() { emit pageChosen(other); });
        registerInteractive(key, true);
        m_area->column()->addWidget(key);
    }

    auto* back = new AACKeyButton(tr("Back"), aac, this);
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    registerInteractive(back, true);
    m_area->column()->addWidget(back);
    m_area->column()->addStretch();
}

QLayout* AACHelpScreen::rootLayout() const
{
    return m_area->column();
}

void AACHelpScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    if (std::exchange(m_opened, true))
        return;
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived, which is on Back
        m_area->startAtTop();
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakAtOnce(m_help);
    });
}
