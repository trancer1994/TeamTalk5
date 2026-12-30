#pragma once
class AACToggle;
class AACKeyButton;
class QLabel;
class QVBoxLayout;
#include "AACScreenBase.h"
#include "core/AACSetupConfig.h"

class AACSetupSummaryScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSetupSummaryScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    void setConfig(const AACSetupConfig& cfg);
    bool helpMode() const; // as it is now, also before Finish

    // Says what was chosen, for people who cannot see it
    QString screenLevelHelp() const override;
    QLayout* rootLayout() const override; // the labels too, so that Large targets enlarges them

    bool goBack() override { emit backRequested(); return true; }

signals:
    void backRequested();
    void setupComplete(const AACSetupConfig& cfg);

private:
    // How fast scanning moves, or how long a dwell takes. Used at once, so that people can feel it.
    void showSpeed();
    void changeSpeed(int step);
    QString speedText() const;
    QLabel* m_speed = nullptr;
    AACKeyButton* m_slowerKey = nullptr;
    AACKeyButton* m_fasterKey = nullptr;

    AACSetupConfig m_cfg;
    QVBoxLayout* m_column = nullptr;
    QLabel* m_summaryComm = nullptr;
    QLabel* m_summaryTyping = nullptr;
    QLabel* m_summaryVocab = nullptr;
    AACToggle* m_helpModeToggle = nullptr;
    AACKeyButton* m_finishButton = nullptr;
};
