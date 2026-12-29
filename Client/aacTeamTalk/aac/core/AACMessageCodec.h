#pragma once

#include <QString>
#include "aac/models/AACMessage.h"
#include "aac/backend/AACTeamTalk.h"

// Between AAC messages and TeamTalk's whole text messages.
// The text goes beside TextMessage, never in it, because that has a fixed
// size and an AAC message does not.
namespace AACMessageCodec
{
    using Text = AACTeamTalk::Text;

    TextMessage address(const AACMessage& aac);
    Text encodeText(const QString& text);

    AACMessage decode(const TextMessage& from,
                      const Text& text,
                      const QString& fromUsername);
}
