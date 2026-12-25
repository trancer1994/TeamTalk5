#include "aac/core/AACMessageCodec.h"

namespace AACMessageCodec
{
    TextMessage address(const AACMessage& aac)
    {
        TextMessage to = {};
        to.nMsgType   = aac.isPrivate ? MSGTYPE_USER : MSGTYPE_CHANNEL;
        to.nToUserID  = aac.isPrivate ? aac.toUserId : 0;
        to.nChannelID = aac.isPrivate ? 0 : aac.channelId;
        return to;
    }

    Text encodeText(const QString& text)
    {
#if defined(Q_OS_WIN)
        return text.toStdWString();
#else
        return text.toStdString();
#endif
    }

    AACMessage decode(const TextMessage& from,
                      const Text& text,
                      const QString& fromUsername)
    {
        AACMessage aac;

#if defined(Q_OS_WIN)
        aac.text         = QString::fromStdWString(text);
#else
        aac.text         = QString::fromStdString(text);
#endif
        aac.isPrivate    = from.nMsgType == MSGTYPE_USER;
        aac.fromUserId   = from.nFromUserID;
        aac.fromUsername = fromUsername;
        aac.channelId    = from.nChannelID;
        aac.timestamp    = QDateTime::currentDateTime();

        return aac;
    }
}
