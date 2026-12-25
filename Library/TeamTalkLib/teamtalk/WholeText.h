/*
 * Copyright (c) 2005-2018, BearWare.dk
 * 
 * Contact Information:
 *
 * Bjoern D. Rasmussen
 * Kirketoften 5
 * DK-8260 Viby J
 * Denmark
 * Email: contact@bearware.dk
 * Phone: +45 20 20 54 59
 * Web: http://www.bearware.dk
 *
 * This source code is part of the TeamTalk SDK owned by
 * BearWare.dk. Use of this file, or its compiled unit, requires a
 * TeamTalk SDK License Key issued by BearWare.dk.
 *
 * The TeamTalk SDK License Agreement along with its Terms and
 * Conditions are outlined in the file License.txt included with the
 * TeamTalk SDK distribution.
 *
 */

/*
 * Text messages without a length limit.
 *
 * A message travels in one piece when both ends know TT_WHOLETEXT.
 * Everyone else gets it in parts small enough for older versions of
 * TeamTalk, marked with TT_TEXTMSG_MORE, and it is joined again on
 * arrival. Text is never cut, and no length is ever refused.
 */

#if !defined(TT_WHOLETEXT_H)
#define TT_WHOLETEXT_H

#include "Common.h"
#include "TeamTalkDefs.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <tuple>
#include <vector>

namespace teamtalk {

    // The most UTF-8 bytes older versions of TeamTalk keep of a message.
    // This is the size of a hidden part, not a limit on a message.
    constexpr size_t TEXTPART_BYTES = MAX_STRING_LENGTH;

    // Splits text without breaking a character. The parts put together are
    // exactly the text. Empty text is one empty part.
    std::vector<tstring> SplitText(const tstring& text, size_t maxbytes = TEXTPART_BYTES);

    // The message itself if it fits in one part, otherwise its parts
    std::vector<TextMessage> SplitTextMessage(const TextMessage& msg);

    // Puts the parts of incoming messages together again
    class TextJoiner
    {
    public:
        // Returns the whole message once its last part has arrived
        std::optional<TextMessage> Add(const TextMessage& part);
        // Messages whose last part can no longer arrive, with 'more' set, so
        // the text that did arrive isn't lost. 0 means from everyone.
        std::vector<TextMessage> TakeUnfinished(int from_userid);

    private:
        // from, type, to, channel
        using key_t = std::tuple<int, int, int, int>;
        std::map<key_t, TextMessage> m_unfinished;
    };

    // Sends messages in order. All parts of a message share one command ID,
    // so to the application a message is one command with one result.
    //
    // If the account has flood protection then parts are sent one by one at
    // half the permitted speed, and a part the server refuses because of
    // flooding is sent again.
    class TextSender
    {
    public:
        struct Command
        {
            int cmdid = 0;
            TextMessage msg;
        };

        enum class Reply
        {
            NOT_TEXT,   // the command ID isn't a text message
            MORE,       // nothing to tell the application yet
            DONE,       // the whole message was accepted
            FAILED      // the message was refused, see LastError()
        };

        void SetFloodLimit(int n_cmds, int msec);
        void Add(int cmdid, const TextMessage& msg, bool wholetext);
        // The next command to transmit, if any may be transmitted now
        std::optional<Command> Next(int64_t now_msec);
        // Whether the next part is held back until later
        bool Waiting() const;

        // True the first time the server begins on this command ID, and for
        // any command ID that isn't a text message
        bool Begin(int cmdid);
        Reply Ok(int cmdid, int64_t now_msec);
        Reply Error(int cmdid, int errorno, int64_t now_msec);
        bool Busy(int cmdid) const;
        // Why the last message to fail was refused
        int LastError() const { return m_error; }
        void Clear();

    private:
        struct Outgoing
        {
            int cmdid = 0;
            std::vector<TextMessage> parts;
            size_t sent = 0;
            size_t answered = 0;
            bool begun = false;
            bool failed = false;
        };

        bool Limited() const { return m_flood_cmds > 0 && m_flood_msec > 0; }
        Reply Answered(int64_t now_msec);

        std::deque<Outgoing> m_queue;
        int m_flood_cmds = 0, m_flood_msec = 0;
        int64_t m_notbefore = 0;
        int m_error = 0;
        // A message which failed after some of its parts were accepted. The
        // receiver must be told it has ended before the next one arrives.
        std::optional<TextMessage> m_unclosed;
    };
}

#endif
