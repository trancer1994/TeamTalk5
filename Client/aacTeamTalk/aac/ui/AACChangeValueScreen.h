#pragma once

#include "AACScreenBase.h"

#include <QPointer>

class AACComboBox;
class AACKeyButton;
class AACSlider;
class QLabel;
class QVBoxLayout;

// Changes a slider or a drop-down list with keys alone, so that switches, scanning, sip and puff,
// dwell and eye gaze can do it too. A slider gets More and Less. A list gets a key for each choice.
// A slider changes straight away, as it does with the arrow keys.
class AACChangeValueScreen : public AACScreenBase
{
    Q_OBJECT
public:
    // The control must be an AACSlider or an AACComboBox
    AACChangeValueScreen(QWidget* control, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }

    // Where More or Less goes from here. Long sliders go in bigger steps, to round numbers.
    static int nextValue(int value, int lowest, int highest, int single, bool more);

protected:
    void showEvent(QShowEvent* event) override;

private:
    void addSlider(QVBoxLayout* column);
    void addChoices(QVBoxLayout* column);
    void change(bool more);
    void choose(int index, const QString& text);
    void showValue();
    QString value() const;
    void say(const QString& text);

    QPointer<AACSlider> m_slider;
    QPointer<AACComboBox> m_list;
    QString m_name;
    QLabel* m_value = nullptr;
    AACKeyButton* m_chosenKey = nullptr;
    bool m_said = false;
};
