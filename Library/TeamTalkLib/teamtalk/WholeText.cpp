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

#include "WholeText.h"
#include "Commands.h"

#include <utility>

namespace teamtalk {

    // Number of units in the character at 'pos', and its size in UTF-8
    static std::pair<size_t, size_t> CharacterAt(const tstring& text, size_t pos)
    {
#if defined(UNICODE)
        auto const c = static_cast<uint32_t>(text[pos]);
        if (c < 0x80)
            return {1, 1};
        if (c < 0x800)
            return {1, 2};
        if (c >= 0xD800 && c < 0xDC00 && pos + 1 < text.length())
        {
            auto const low = static_cast<uint32_t>(text[pos + 1]);
            if (low >= 0xDC00 && low < 0xE000)
                return {2, 4};
        }
        return {1, 3};
#else
        size_t n = 1;
        while (n < 4 && pos + n < text.length() && (static_cast<unsigned char>(text[pos + n]) & 0xC0) == 0x80)
            ++n;
        return {n, n};
#endif
    }

    std::vector<tstring> SplitText(const tstring& text, size_t maxbytes/* = TEXTPART_BYTES*/)
    {
        std::vector<tstring> parts;
        size_t begin = 0;
        size_t bytes = 0;
        for (size_t pos = 0; pos < text.length();)
        {
            auto const [units, size] = CharacterAt(text, pos);
            if (bytes + size > maxbytes && pos > begin)
            {
                parts.push_back(text.substr(begin, pos - begin));
                begin = pos;
                bytes = 0;
            }
            bytes += size;
            pos += units;
        }
        parts.push_back(text.substr(begin));
        return parts;
    }

    std::vector<TextMessage> SplitTextMessage(const TextMessage& msg)
    {
        std::vector<TextMessage> result;
        for (auto& text : SplitText(msg.content))
        {
            TextMessage part;
            part.msgType = msg.msgType;
            part.from_userid = msg.from_userid;
            part.from_username = msg.from_username;
            part.to_userid = msg.to_userid;
            part.channelid = msg.channelid;
            part.content = std::move(text);
            part.more = true;
            result.push_back(std::move(part));
        }
        result.back().more = msg.more;
        return result;
    }

    std::optional<TextMessage> TextJoiner::Add(const TextMessage& part)
    {
        key_t const key(part.from_userid, static_cast<int>(part.msgType), part.to_userid, part.channelid);
        auto ite = m_unfinished.find(key);
        if (ite == m_unfinished.end())
        {
            if (!part.more)
                return part;
            m_unfinished.emplace(key, part);
            return {};
        }

        ite->second.content += part.content;
        if (part.more)
            return {};

        TextMessage whole = std::move(ite->second);
        whole.more = false;
        m_unfinished.erase(ite);
        return whole;
    }

    std::vector<TextMessage> TextJoiner::TakeUnfinished(int from_userid)
    {
        std::vector<TextMessage> result;
        for (auto ite = m_unfinished.begin(); ite != m_unfinished.end();)
        {
            if (from_userid == 0 || std::get<0>(ite->first) == from_userid)
            {
                result.push_back(std::move(ite->second));
                ite = m_unfinished.erase(ite);
            }
            else
                ++ite;
        }
        return result;
    }

    void TextSender::SetFloodLimit(int n_cmds, int msec)
    {
        m_flood_cmds = n_cmds;
        m_flood_msec = msec;
    }

    void TextSender::Add(int cmdid, const TextMessage& msg, bool wholetext)
    {
        if (m_queue.empty())
            m_notbefore = 0;

        Outgoing out;
        out.cmdid = cmdid;
        if (wholetext)
            out.parts.push_back(msg);
        else
            out.parts = SplitTextMessage(msg);

        if (m_unclosed && m_unclosed->msgType == msg.msgType &&
            m_unclosed->to_userid == msg.to_userid && m_unclosed->channelid == msg.channelid)
        {
            out.parts.insert(out.parts.begin(), *std::exchange(m_unclosed, {}));
        }
        m_queue.push_back(std::move(out));
    }

    std::optional<TextSender::Command> TextSender::Next(int64_t now_msec)
    {
        // A message must be finished before the next one starts, otherwise a
        // failed part could end up inside another message
        if (m_queue.empty())
            return {};

        auto& out = m_queue.front();
        if (out.failed || out.sent == out.parts.size())
            return {};
        if (Limited() && (out.sent > out.answered || now_msec < m_notbefore))
            return {};

        return Command{out.cmdid, out.parts[out.sent++]};
    }

    bool TextSender::Waiting() const
    {
        return !m_queue.empty() && Limited() && !m_queue.front().failed &&
            m_queue.front().sent == m_queue.front().answered;
    }

    bool TextSender::Begin(int cmdid)
    {
        if (!Busy(cmdid))
            return true;
        return !std::exchange(m_queue.front().begun, true);
    }

    bool TextSender::Busy(int cmdid) const
    {
        return !m_queue.empty() && m_queue.front().cmdid == cmdid;
    }

    TextSender::Reply TextSender::Answered(int64_t now_msec)
    {
        auto& out = m_queue.front();
        ++out.answered;
        if (Limited())
            m_notbefore = now_msec + (2 * static_cast<int64_t>(m_flood_msec)) / m_flood_cmds;

        // Parts already on their way are still answered after a failure
        if (out.answered < (out.failed ? out.sent : out.parts.size()))
            return Reply::MORE;

        bool const failed = out.failed;
        m_queue.pop_front();
        return failed ? Reply::FAILED : Reply::DONE;
    }

    TextSender::Reply TextSender::Ok(int cmdid, int64_t now_msec)
    {
        return Busy(cmdid) ? Answered(now_msec) : Reply::NOT_TEXT;
    }

    TextSender::Reply TextSender::Error(int cmdid, int errorno, int64_t now_msec)
    {
        if (!Busy(cmdid))
            return Reply::NOT_TEXT;

        auto& out = m_queue.front();
        if (errorno == TT_CMDERR_COMMAND_FLOOD && Limited())
        {
            // Not a refusal of the message. Let the server's time window
            // pass and send the same part again.
            --out.sent;
            m_notbefore = now_msec + m_flood_msec + 100;
            return Reply::MORE;
        }
        if (out.answered > 0 && !out.failed)
        {
            TextMessage end = out.parts.front();
            end.content.clear();
            end.more = false;
            m_unclosed = end;
        }
        if (!out.failed)
            m_error = errorno;
        out.failed = true;
        return Answered(now_msec);
    }

    void TextSender::Clear()
    {
        m_queue.clear();
        m_unclosed.reset();
        m_notbefore = 0;
    }
}
