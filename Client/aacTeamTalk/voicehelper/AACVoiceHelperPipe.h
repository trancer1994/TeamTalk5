#pragma once

#include <windows.h>

#include <cstring>
#include <mutex>
#include <string>
#include <vector>

// How the app and AACVoiceHelper talk to each other, through the helper's standard input and
// output. Every message is its kind, its size and then its contents.
enum class AACHelperMessage : unsigned
{
    // From the app
    List = 1, // which voices are there?
    Speak,    // number, system, voice id, text, speed, pitch
    Cancel,   // stop what is being made

    // From the helper
    Voice,    // system, id, name, locale, gender
    ListEnd,
    Piece,    // number, sample rate, words, sound
    Done,     // number, whether it worked
};

enum AACHelperSystem { AACHelperSapi5 = 5, AACHelperSapi4 = 4 };

class AACHelperData
{
public:
    std::vector<char> bytes;

    void add(const void* data, size_t size)
    {
        const char* from = static_cast<const char*>(data);
        bytes.insert(bytes.end(), from, from + size);
    }
    void add(int value) { add(&value, sizeof(value)); }
    void add(double value) { add(&value, sizeof(value)); }
    void add(const std::wstring& text)
    {
        add(int(text.size()));
        add(text.data(), text.size() * sizeof(wchar_t));
    }

    // Reading goes from the start. What isn't there is empty.
    bool take(void* data, size_t size)
    {
        if (size > bytes.size() - m_read)
            return false;
        if (size)
            memcpy(data, bytes.data() + m_read, size);
        m_read += size;
        return true;
    }
    int takeInt()
    {
        int value = 0;
        take(&value, sizeof(value));
        return value;
    }
    double takeDouble()
    {
        double value = 0;
        take(&value, sizeof(value));
        return value;
    }
    std::wstring takeText()
    {
        const int size = takeInt();
        if (size <= 0 || size_t(size) > left() / sizeof(wchar_t))
            return {};
        std::wstring text(size_t(size), L'\0');
        take(&text[0], text.size() * sizeof(wchar_t));
        return text;
    }
    size_t left() const { return bytes.size() - m_read; }

private:
    size_t m_read = 0;
};

inline bool aacPipeWrite(HANDLE pipe, AACHelperMessage kind, const AACHelperData& data)
{
    // In one go, so that two threads can't mix their messages
    std::vector<char> all;
    const unsigned head[2] = { unsigned(kind), unsigned(data.bytes.size()) };
    all.insert(all.end(), reinterpret_cast<const char*>(head), reinterpret_cast<const char*>(head) + sizeof(head));
    all.insert(all.end(), data.bytes.begin(), data.bytes.end());
    for (size_t done = 0; done < all.size();) {
        DWORD written = 0;
        if (!WriteFile(pipe, all.data() + done, DWORD(all.size() - done), &written, nullptr))
            return false;
        done += written;
    }
    return true;
}

inline bool aacPipeRead(HANDLE pipe, void* data, size_t size)
{
    for (size_t done = 0; done < size;) {
        DWORD got = 0;
        if (!ReadFile(pipe, static_cast<char*>(data) + done, DWORD(size - done), &got, nullptr) || got == 0)
            return false;
        done += got;
    }
    return true;
}

// Waits for a whole message. False when the other side has gone.
inline bool aacPipeRead(HANDLE pipe, AACHelperMessage& kind, AACHelperData& data)
{
    unsigned head[2] = {};
    if (!aacPipeRead(pipe, head, sizeof(head)) || head[1] > 64 * 1024 * 1024)
        return false;
    kind = AACHelperMessage(head[0]);
    data = {};
    data.bytes.resize(head[1]);
    return aacPipeRead(pipe, data.bytes.data(), data.bytes.size());
}
