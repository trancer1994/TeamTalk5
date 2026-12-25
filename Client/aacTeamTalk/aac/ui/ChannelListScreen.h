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
    void setChannels(const QList<ChannelInfo>& channels);

signals:
    void channelChosen(const QString& id);
    void backRequested();
    void refreshRequested();

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    QList<ChannelInfo> m_channels;
    QVector<AACKeyButton*> m_channelButtons;
    QVBoxLayout* m_list = nullptr;
    void announceChannelCount(int count);
};
