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
    bool goBack() override { emit backRequested(); return true; }
    void setChannels(const QList<ChannelInfo>& channels);
    void refresh(); // the Refresh key, and F5 from the main window

signals:
    void channelChosen(const QString& id);
    void backRequested();
    void refreshRequested();

private:
    QList<ChannelInfo> m_channels;
    QVector<AACKeyButton*> m_channelButtons;
    QVBoxLayout* m_list = nullptr;
    void announceChannelCount(int count);
};
