#pragma once

#include <QString>
#include "aac/models/AACMessage.h"

#include "common.h"

namespace AACMessageCodec
{
    void encodeToTeamTalk(const AACMessage& aac,
                          TextMessage& tt,
                          TTInstance* ttInstance);

    AACMessage decodeFromTeamTalk(const TextMessage& tt,
                                  const QString& fromUsername);
}
