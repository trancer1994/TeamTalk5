#pragma once
#include "AACScreenBase.h"
#include "aac/channelinfo.h"

class AACKeyButton;
class QVBoxLayout;

class ChannelListScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit ChannelListScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;
    QString keyboardHelp() const override;
    bool goBack() override { emit backRequested(); return true; }
    // Says how many there are, unless the person is not going to see them
    void setChannels(const QList<ChannelInfo>& channels, bool sayHowMany = true);
    void refresh(); // the Refresh key, and F5 from the main window

signals:
    void channelChosen(const QString& id);
    void backRequested();
    void refreshRequested();
    void switchAccountRequested();

protected:
    QList<QWidget*> extraWidgets() const override;

private:
    QList<ChannelInfo> m_channels;
    QVector<AACKeyButton*> m_channelButtons;
    QVBoxLayout* m_list = nullptr;
    AACKeyButton* m_refreshBtn = nullptr;
    AACKeyButton* m_accountBtn = nullptr;
    void announceChannelCount(int count);
};
