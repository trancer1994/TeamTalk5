#pragma once
#include "AACScreenBase.h"
#include "AACFramework.h"

#include <QVector>

class AACKeyButton;
class AACSlider;

class AACSipPuffConfigScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSipPuffConfigScreen(AACAccessibilityManager* aac,
                                    QWidget* parent = nullptr);

signals:
    // Sent whenever something changes here, so nothing is lost by going back
    void sipPuffConfigured(int sipThreshold,
                           int puffThreshold,
                           SipPuffMapping mapping);

private:
    struct Choice {
        AACKeyButton* key;
        QString text;
        QString name;
        SipPuffMapping mapping;
    };

    void save();
    void showChoice();
    void onModesChanged(const AACModeFlags& modes);

    AACSlider* m_sip = nullptr;
    AACSlider* m_puff = nullptr;
    SipPuffMapping m_mapping;
    QVector<Choice> m_choices;
    bool m_syncing = false;
};
