#include "AACSapi4Voices.h"

#include <windows.h>
#include <objbase.h>
#include <mmreg.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>

using Microsoft::WRL::ComPtr;

// SAPI 4 is no longer in the Windows SDK, so what is needed of it is described here
namespace {

using QWORD = unsigned long long;

struct SDATA { void* data; DWORD size; };

struct TTSMODEINFOW
{
    GUID engine;
    wchar_t maker[262];
    wchar_t product[262];
    GUID mode;
    wchar_t modeName[262];
    struct { LANGID id; wchar_t dialect[64]; } language;
    wchar_t speaker[262];
    wchar_t style[262];
    WORD gender; // 0 is neutral, 1 female and 2 male
    WORD age;
    DWORD features;
    DWORD interfaces;
    DWORD engineFeatures;
};

constexpr DWORD FeatureSpeed = 4;
constexpr DWORD FeaturePitch = 8;

constexpr HRESULT NeedsFormat = HRESULT(0x80040202);
constexpr HRESULT NotEnoughRoom = HRESULT(0x80040101);
constexpr HRESULT FormatNotSupported = HRESULT(0x80040102);
constexpr HRESULT DeviceBusy = HRESULT(0x80040103);
constexpr HRESULT BadNotifySink = HRESULT(0x80040219);
constexpr HRESULT AlreadyClaimed = HRESULT(0x8004021D);
constexpr HRESULT NotClaimed = HRESULT(0x8004021E);
constexpr HRESULT AlreadyStarted = HRESULT(0x80040220);

const CLSID TtsEnumerator = { 0xD67C0280, 0xC743, 0x11cd, { 0x80, 0xE5, 0x00, 0xAA, 0x00, 0x3E, 0x4B, 0x50 } };

MIDL_INTERFACE("28016060-4A47-101B-931A-00AA0047BA4F") ITTSCentralW : IUnknown
{
    STDMETHOD(Inject)(LPCWSTR) = 0;
    STDMETHOD(ModeGet)(TTSMODEINFOW*) = 0;
    STDMETHOD(Phoneme)(int, DWORD, SDATA, SDATA*) = 0;
    STDMETHOD(PosnGet)(QWORD*) = 0;
    STDMETHOD(TextData)(int characterSet, DWORD flags, SDATA text, void* notify, IID notifyId) = 0;
    STDMETHOD(ToFileTime)(QWORD*, FILETIME*) = 0;
    STDMETHOD(AudioPause)() = 0;
    STDMETHOD(AudioResume)() = 0;
    STDMETHOD(AudioReset)() = 0;
    STDMETHOD(Register)(void*, IID, DWORD*) = 0;
    STDMETHOD(UnRegister)(DWORD) = 0;
};

MIDL_INTERFACE("6B837B20-4A47-101B-931A-00AA0047BA4F") ITTSEnumW : IUnknown
{
    STDMETHOD(Next)(ULONG, TTSMODEINFOW*, ULONG*) = 0;
    STDMETHOD(Skip)(ULONG) = 0;
    STDMETHOD(Reset)() = 0;
    STDMETHOD(Clone)(ITTSEnumW**) = 0;
    STDMETHOD(Select)(GUID mode, ITTSCentralW**, IUnknown* audio) = 0;
};

MIDL_INTERFACE("1287A280-4A47-101B-931A-00AA0047BA4F") ITTSAttributesW : IUnknown
{
    STDMETHOD(PitchGet)(WORD*) = 0;
    STDMETHOD(PitchSet)(WORD) = 0;
    STDMETHOD(RealTimeGet)(DWORD*) = 0;
    STDMETHOD(RealTimeSet)(DWORD) = 0;
    STDMETHOD(SpeedGet)(DWORD*) = 0;
    STDMETHOD(SpeedSet)(DWORD) = 0;
    STDMETHOD(VolumeGet)(DWORD*) = 0;
    STDMETHOD(VolumeSet)(DWORD) = 0;
};

MIDL_INTERFACE("E4963D40-C743-11cd-80E5-00AA003E4B50") ITTSBufNotifySink : IUnknown
{
    STDMETHOD(TextDataDone)(QWORD, DWORD) = 0;
    STDMETHOD(TextDataStarted)(QWORD) = 0;
    STDMETHOD(BookMark)(QWORD, DWORD) = 0;
    STDMETHOD(WordPosition)(QWORD, DWORD) = 0;
};

MIDL_INTERFACE("ACB08C00-C743-11cd-80E5-00AA003E4B50") IAudioDestNotifySink : IUnknown
{
    STDMETHOD(AudioStop)(WORD) = 0;
    STDMETHOD(AudioStart)() = 0;
    STDMETHOD(FreeSpace)(DWORD, BOOL) = 0;
    STDMETHOD(BookMark)(DWORD, BOOL) = 0;
};

MIDL_INTERFACE("F546B340-C743-11cd-80E5-00AA003E4B50") IAudio : IUnknown
{
    STDMETHOD(Flush)() = 0;
    STDMETHOD(LevelGet)(DWORD*) = 0;
    STDMETHOD(LevelSet)(DWORD) = 0;
    STDMETHOD(PassNotify)(void*, IID) = 0;
    STDMETHOD(PosnGet)(QWORD*) = 0;
    STDMETHOD(Claim)() = 0;
    STDMETHOD(UnClaim)() = 0;
    STDMETHOD(Start)() = 0;
    STDMETHOD(Stop)() = 0;
    STDMETHOD(TotalGet)(QWORD*) = 0;
    STDMETHOD(ToFileTime)(QWORD*, FILETIME*) = 0;
    STDMETHOD(WaveFormatGet)(SDATA*) = 0;
    STDMETHOD(WaveFormatSet)(SDATA) = 0;
};

MIDL_INTERFACE("2EC34DA0-C743-11cd-80E5-00AA003E4B50") IAudioDest : IUnknown
{
    STDMETHOD(FreeSpace)(DWORD*, BOOL*) = 0;
    STDMETHOD(DataSet)(void*, DWORD) = 0;
    STDMETHOD(BookMark)(DWORD) = 0;
};

// Looks like speakers to the voice, but collects the sound. It "plays" everything at once, so a
// message is ready long before it could have been said aloud.
//
// The voice is told what happened by tellVoice(), from the message loop and never while the
// voice is calling, because many voices can't cope with that.
class CollectingSpeakers : public IAudio, public IAudioDest
{
public:
    // ---- for AACSapi4Speaker ----

    void begin()
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        m_sound.clear();
        m_from = m_written;
        m_claimedSinceBegin = false;
    }

    std::vector<short> take()
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        const int frame = std::max<int>(1, m_format.nBlockAlign);
        const size_t frames = m_sound.size() / frame;
        std::vector<short> sound(frames);
        for (size_t i = 0; i < frames; ++i) {
            int sum = 0;
            for (int channel = 0; channel < m_format.nChannels; ++channel) {
                if (m_format.wBitsPerSample == 8) {
                    sum += (int(static_cast<unsigned char>(m_sound[i * frame + channel])) - 128) * 256;
                } else {
                    short sample = 0;
                    memcpy(&sample, &m_sound[i * frame + channel * 2], 2);
                    sum += sample;
                }
            }
            sound[i] = short(sum / std::max<int>(1, m_format.nChannels));
        }
        m_sound.erase(m_sound.begin(), m_sound.begin() + frames * frame);
        return sound;
    }

    int sampleRate()
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        return int(m_format.nSamplesPerSec);
    }

    int frameAt(QWORD position)
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        return position <= m_from || !m_format.nBlockAlign ? 0 : int((position - m_from) / m_format.nBlockAlign);
    }

    bool finished()
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        return m_claimedSinceBegin && m_state == Closed && m_news.empty();
    }

    void tellVoice()
    {
        for (;;) {
            News news = {};
            ComPtr<IAudioDestNotifySink> voice;
            {
                std::lock_guard<std::recursive_mutex> lock(m_mutex);
                if (m_started && m_played != m_written) {
                    m_played = m_written;
                    m_news.push_back({ News::Room, 0, FALSE });
                }
                while (m_started && !m_marks.empty() && m_marks.front().first <= m_played) {
                    m_news.push_back({ News::Mark, m_marks.front().second, FALSE });
                    m_marks.pop_front();
                }
                if (m_state == Closing && m_played == m_written && m_marks.empty()) {
                    m_state = Closed;
                    m_started = false;
                    m_news.push_back({ News::Stopped, 0, FALSE });
                }
                if (m_news.empty())
                    return;
                news = m_news.front();
                m_news.pop_front();
                voice = m_voice;
            }
            if (!voice)
                continue;
            switch (news.kind) {
            case News::Started: voice->AudioStart(); break;
            case News::Stopped: voice->AudioStop(0); break;
            case News::Mark:    voice->BookMark(news.mark, news.flushed); break;
            case News::Room:
                voice->FreeSpace(room(), FALSE);
                return; // the rest later, so that a long message can be heard while it is made
            }
        }
    }

    void forgetVoice()
    {
        ComPtr<IAudioDestNotifySink> voice;
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        voice.Swap(m_voice);
        m_news.clear();
        m_marks.clear();
    }

    // ---- IUnknown ----

    STDMETHODIMP QueryInterface(REFIID id, void** out) override
    {
        if (!out)
            return E_POINTER;
        if (id == __uuidof(IUnknown) || id == __uuidof(IAudio))
            *out = static_cast<IAudio*>(this);
        else if (id == __uuidof(IAudioDest))
            *out = static_cast<IAudioDest*>(this);
        else
            return *out = nullptr, E_NOINTERFACE;
        return S_OK;
    }
    // Its owner deletes it. Some voices let go of it once too often.
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    // ---- IAudio ----

    STDMETHODIMP Flush() override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (!m_format.nBlockAlign)
            return NeedsFormat;
        for (const auto& mark : m_marks)
            m_news.push_back({ News::Mark, mark.second, TRUE });
        m_marks.clear();
        m_played = m_written;
        return S_OK;
    }
    STDMETHODIMP LevelGet(DWORD* level) override { return *level = m_level, S_OK; }
    STDMETHODIMP LevelSet(DWORD level) override { return m_level = level, S_OK; }
    STDMETHODIMP PassNotify(void* voice, IID id) override
    {
        if (voice && id != __uuidof(IAudioDestNotifySink))
            return BadNotifySink;
        ComPtr<IAudioDestNotifySink> sink = static_cast<IAudioDestNotifySink*>(voice);
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        m_voice.Swap(sink);
        return S_OK;
    }
    STDMETHODIMP PosnGet(QWORD* position) override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        return *position = m_played, m_format.nBlockAlign ? S_OK : NeedsFormat;
    }
    STDMETHODIMP Claim() override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (!m_format.nBlockAlign)
            return NeedsFormat;
        if (m_state == Open)
            return AlreadyClaimed;
        m_claimedSinceBegin = true;
        if (m_state == Closed)
            m_news.push_back({ News::Started, 0, FALSE });
        m_state = Open;
        return S_OK;
    }
    STDMETHODIMP UnClaim() override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (m_state != Open)
            return NotClaimed;
        m_state = Closing;
        if (!m_started) // nothing will be played, so there is nothing to wait for
            m_played = m_written;
        return S_OK;
    }
    STDMETHODIMP Start() override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (m_state != Open)
            return NotClaimed;
        if (m_started)
            return AlreadyStarted;
        m_started = true;
        return S_OK;
    }
    STDMETHODIMP Stop() override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        m_started = false;
        return S_OK;
    }
    STDMETHODIMP TotalGet(QWORD* total) override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        return *total = m_written, m_format.nBlockAlign ? S_OK : NeedsFormat;
    }
    STDMETHODIMP ToFileTime(QWORD* position, FILETIME* time) override
    {
        if (!position || !time)
            return E_INVALIDARG;
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (!m_format.nAvgBytesPerSec)
            return NeedsFormat;
        GetSystemTimeAsFileTime(time);
        ULARGE_INTEGER at = { { time->dwLowDateTime, time->dwHighDateTime } };
        at.QuadPart += (LONGLONG(*position) - LONGLONG(m_played)) * 10000000 / LONGLONG(m_format.nAvgBytesPerSec);
        *time = { at.LowPart, at.HighPart };
        return S_OK;
    }
    STDMETHODIMP WaveFormatGet(SDATA* format) override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (!m_format.nBlockAlign)
            return NeedsFormat;
        format->size = sizeof(WAVEFORMATEX);
        format->data = CoTaskMemAlloc(format->size); // the voice frees it
        if (!format->data)
            return E_OUTOFMEMORY;
        memcpy(format->data, &m_format, format->size);
        return S_OK;
    }
    STDMETHODIMP WaveFormatSet(SDATA format) override
    {
        WAVEFORMATEX wanted = {};
        if (!format.data || format.size < sizeof(PCMWAVEFORMAT))
            return E_INVALIDARG;
        memcpy(&wanted, format.data, sizeof(PCMWAVEFORMAT));
        if (wanted.wFormatTag != WAVE_FORMAT_PCM || (wanted.wBitsPerSample != 8 && wanted.wBitsPerSample != 16)
            || wanted.nChannels < 1 || wanted.nChannels > 2 || !wanted.nSamplesPerSec)
            return FormatNotSupported;
        wanted.nBlockAlign = WORD(wanted.nChannels * wanted.wBitsPerSample / 8);
        wanted.nAvgBytesPerSec = wanted.nSamplesPerSec * wanted.nBlockAlign;
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (m_format.nBlockAlign && memcmp(&wanted, &m_format, sizeof(wanted)) != 0)
            return DeviceBusy;
        m_format = wanted;
        return S_OK;
    }

    // ---- IAudioDest ----

    STDMETHODIMP FreeSpace(DWORD* bytes, BOOL* end) override
    {
        if (bytes)
            *bytes = room();
        if (end)
            *end = FALSE;
        return bytes && *bytes ? S_OK : m_format.nBlockAlign ? S_OK : NeedsFormat;
    }
    STDMETHODIMP DataSet(void* data, DWORD size) override
    {
        if (!data)
            return E_INVALIDARG;
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        if (!m_format.nBlockAlign)
            return NeedsFormat;
        if (m_state != Open)
            return NotClaimed;
        if (size > room())
            return NotEnoughRoom;
        const char* bytes = static_cast<const char*>(data);
        m_sound.insert(m_sound.end(), bytes, bytes + size);
        m_written += size;
        return S_OK;
    }
    STDMETHODIMP BookMark(DWORD mark) override
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        m_marks.push_back({ m_written, mark });
        return S_OK;
    }

private:
    struct News {
        enum Kind { Started, Stopped, Mark, Room } kind;
        DWORD mark;
        BOOL flushed;
    };
    enum State { Closed, Open, Closing };

    // SAPI 4 wants room for at least two seconds
    DWORD room()
    {
        std::lock_guard<std::recursive_mutex> lock(m_mutex);
        const QWORD all = m_format.nAvgBytesPerSec * 2, used = m_written - m_played;
        return used < all ? DWORD(all - used) : 0;
    }

    std::recursive_mutex m_mutex; // some voices have threads of their own
    ComPtr<IAudioDestNotifySink> m_voice;
    WAVEFORMATEX m_format = {};
    State m_state = Closed;
    bool m_started = false;
    bool m_claimedSinceBegin = false;
    DWORD m_level = 0xFFFFFFFF;
    QWORD m_written = 0; // in bytes since the start, as SAPI 4 counts
    QWORD m_played = 0;
    QWORD m_from = 0;    // where this message began
    std::deque<std::pair<QWORD, DWORD>> m_marks;
    std::deque<News> m_news;
    std::vector<char> m_sound;
};

// Hears from the voice which word begins, and that it has said everything
class TextNews : public ITTSBufNotifySink
{
public:
    std::mutex mutex;
    std::vector<std::pair<QWORD, DWORD>> words; // where in the sound, and where in the text
    bool done = false;

    STDMETHODIMP QueryInterface(REFIID id, void** out) override
    {
        if (!out)
            return E_POINTER;
        if (id != __uuidof(IUnknown) && id != __uuidof(ITTSBufNotifySink))
            return *out = nullptr, E_NOINTERFACE;
        *out = static_cast<ITTSBufNotifySink*>(this);
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    STDMETHODIMP TextDataDone(QWORD, DWORD) override
    {
        std::lock_guard<std::mutex> lock(mutex);
        done = true;
        return S_OK;
    }
    STDMETHODIMP TextDataStarted(QWORD) override { return S_OK; }
    STDMETHODIMP BookMark(QWORD, DWORD) override { return S_OK; }
    STDMETHODIMP WordPosition(QWORD when, DWORD byte) override
    {
        std::lock_guard<std::mutex> lock(mutex);
        words.push_back({ when, byte });
        return S_OK;
    }
};

void readMessages()
{
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

} // namespace

std::vector<AACSapiVoice> aacSapi4Voices()
{
    std::vector<AACSapiVoice> voices;
    ComPtr<ITTSEnumW> all;
    if (FAILED(CoCreateInstance(TtsEnumerator, nullptr, CLSCTX_ALL, __uuidof(ITTSEnumW), &all)))
        return voices; // SAPI 4 isn't installed
    all->Reset();
    for (;;) {
        TTSMODEINFOW mode = {};
        ULONG found = 0;
        if (FAILED(all->Next(1, &mode, &found)) || found == 0)
            break;
        AACSapiVoice voice;
        wchar_t text[LOCALE_NAME_MAX_LENGTH] = {};
        StringFromGUID2(mode.mode, text, LOCALE_NAME_MAX_LENGTH);
        voice.id = text;
        voice.name = mode.modeName[0] ? mode.modeName : mode.speaker;
        if (LCIDToLocaleName(MAKELCID(mode.language.id, SORT_DEFAULT), text, LOCALE_NAME_MAX_LENGTH, 0))
            voice.locale = text;
        voice.gender = mode.gender == 1 ? AACSapiVoice::Female
            : mode.gender == 2 ? AACSapiVoice::Male : AACSapiVoice::Unknown;
        if (!voice.name.empty())
            voices.push_back(voice);
    }
    return voices;
}

struct AACSapi4Speaker::Voice
{
    std::wstring id;
    CollectingSpeakers speakers; // these two must outlive the voice
    TextNews news;
    ComPtr<ITTSCentralW> central;
    ComPtr<ITTSAttributesW> attributes;
    DWORD speed = 0, slowest = 0, fastest = 0; // in words per minute, if it can be changed
    WORD pitch = 0, lowest = 0, highest = 0;   // in Hz

    ~Voice()
    {
        speakers.forgetVoice();
        attributes.Reset();
        central.Reset();
        readMessages();
    }

    bool open(const std::wstring& voiceId)
    {
        ComPtr<ITTSEnumW> all;
        GUID mode = {};
        if (FAILED(CLSIDFromString(voiceId.c_str(), &mode))
            || FAILED(CoCreateInstance(TtsEnumerator, nullptr, CLSCTX_ALL, __uuidof(ITTSEnumW), &all))
            || FAILED(all->Select(mode, &central, static_cast<IAudio*>(&speakers))) || !central)
            return false;
        id = voiceId;

        // There is no way to ask what the limits are, except by trying the ends
        if (SUCCEEDED(central.As(&attributes))) {
            if (SUCCEEDED(attributes->SpeedGet(&speed))) {
                attributes->SpeedSet(0);
                attributes->SpeedGet(&slowest);
                attributes->SpeedSet(0xFFFFFFFF);
                attributes->SpeedGet(&fastest);
                if (fastest > 0)
                    --fastest; // ViaVoice doesn't like its own maximum
                attributes->SpeedSet(speed);
            }
            if (SUCCEEDED(attributes->PitchGet(&pitch))) {
                attributes->PitchSet(0);
                attributes->PitchGet(&lowest);
                attributes->PitchSet(0xFFFF);
                attributes->PitchGet(&highest);
                attributes->PitchSet(pitch);
            }
        }
        return true;
    }
};

AACSapi4Speaker::AACSapi4Speaker() = default;
AACSapi4Speaker::~AACSapi4Speaker() = default;

bool AACSapi4Speaker::speak(const std::wstring& text, const std::wstring& voiceId, double speed, double pitch,
                            const AACSapiGive& give)
{
    if (!m_voice || m_voice->id != voiceId) {
        m_voice.reset(); // first, because some voices can only be there once
        m_voice = std::make_unique<Voice>();
        if (!m_voice->open(voiceId)) {
            m_voice.reset();
            return false;
        }
    }
    Voice& voice = *m_voice;
    if (voice.fastest > voice.slowest)
        voice.attributes->SpeedSet(std::clamp(DWORD(std::lround(voice.speed * speed)), voice.slowest, voice.fastest));
    if (voice.highest > voice.lowest)
        voice.attributes->PitchSet(WORD(std::clamp<long>(std::lround(voice.pitch * std::pow(2.0, pitch)),
                                                         voice.lowest, voice.highest)));

    voice.speakers.begin();
    {
        std::lock_guard<std::mutex> lock(voice.news.mutex);
        voice.news.words.clear();
        voice.news.done = false;
    }

    // Without marks, so that signs in the text are never taken for commands
    std::wstring words = text;
    if (FAILED(voice.central->TextData(0, 0, { &words[0], DWORD((words.size() + 1) * sizeof(wchar_t)) },
                                       &voice.news, __uuidof(ITTSBufNotifySink)))) {
        m_voice.reset();
        return false;
    }

    AACSapiSilence silence;
    bool wanted = true;
    ULONGLONG lastNews = GetTickCount64();
    for (;;) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
        readMessages();
        voice.speakers.tellVoice();

        AACSapiPiece piece;
        piece.sound = voice.speakers.take();
        piece.sampleRate = voice.speakers.sampleRate();
        if (!piece.sound.empty())
            lastNews = GetTickCount64();
        silence.shorten(piece.sound, piece.sampleRate);
        bool textDone = false;
        {
            std::lock_guard<std::mutex> lock(voice.news.mutex);
            for (const auto& [when, byte] : voice.news.words) {
                const int start = int(byte / sizeof(wchar_t));
                int end = start;
                while (end < int(text.size()) && !iswspace(text[end]))
                    ++end;
                if (end > start)
                    piece.words.push_back({ start, end - start, silence.frame(voice.speakers.frameAt(when)) });
            }
            voice.news.words.clear();
            textDone = voice.news.done;
        }
        wanted = give(piece);

        // Not every voice says both that the text is done and that it needs no speakers any more
        const ULONGLONG quiet = GetTickCount64() - lastNews;
        const bool closed = voice.speakers.finished();
        if (!wanted || (textDone && closed) || ((textDone || closed) && quiet > 300))
            break;
    }

    if (!wanted) {
        voice.central->AudioReset();
        for (int i = 0; i < 40 && !voice.speakers.finished(); ++i) {
            Sleep(5);
            readMessages();
            voice.speakers.tellVoice();
        }
        voice.speakers.take();
    }
    return true;
}
