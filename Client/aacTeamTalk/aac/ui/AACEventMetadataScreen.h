#pragma once
#include "AACWaveformPreview.h"

#include "AACScreenBase.h"
#include "AACConversationRecorder.h"
#include "AACKeyButton.h"

class AACEventMetadataScreen : public AACScreenBase
{
    Q_OBJECT

public:
    explicit AACEventMetadataScreen(const AACConversationRecorder::Event& ev,
                                    AACAccessibilityManager* aac,
                                    QWidget* parent = nullptr);

signals:
    void requestReplayEvent(const AACConversationRecorder::Event& ev);
    void requestExportEvent(const AACConversationRecorder::Event& ev);
    void requestJumpToEvent(const AACConversationRecorder::Event& ev);
    void requestToggleBookmark(const AACConversationRecorder::Event& ev);

private:
    AACConversationRecorder::Event m_event;

    // UI elements
    AACKeyButton* m_labelTimestamp = nullptr;
    AACKeyButton* m_labelType = nullptr;
    AACKeyButton* m_labelText = nullptr;
    AACKeyButton* m_labelDirection = nullptr;
AACWaveformPreview* m_waveform = nullptr;

    AACKeyButton* m_buttonReplay = nullptr;
    AACKeyButton* m_buttonExport = nullptr;
    AACKeyButton* m_buttonClose = nullptr;
    AACKeyButton* m_jumpToBookmarkButton = nullptr;
    AACKeyButton* m_bookmarkToggleButton = nullptr;
bool m_isBookmarked = false;

    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
};
