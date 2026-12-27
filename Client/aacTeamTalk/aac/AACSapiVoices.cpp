#include "AACSapiVoices.h"

#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <cmath>
#include <mutex>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int SampleRate = 22050;

std::wstring attribute(ISpDataKey* attributes, const wchar_t* name)
{
    LPWSTR value = nullptr;
    if (!attributes || FAILED(attributes->GetStringValue(name, &value)) || !value)
        return {};
    const std::wstring found = value;
    CoTaskMemFree(value);
    return found;
}

// Where a voice writes its sound, so that it can be played while the voice goes on
class SoundCollector : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IStream>
{
public:
    std::vector<short> take()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<short> sound(m_bytes.size() / 2);
        memcpy(sound.data(), m_bytes.data(), sound.size() * 2);
        m_bytes.erase(m_bytes.begin(), m_bytes.begin() + sound.size() * 2);
        return sound;
    }

    STDMETHODIMP Write(const void* data, ULONG size, ULONG* written) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const char* bytes = static_cast<const char*>(data);
        m_bytes.insert(m_bytes.end(), bytes, bytes + size);
        m_size += size;
        if (written)
            *written = size;
        return S_OK;
    }
    STDMETHODIMP Seek(LARGE_INTEGER, DWORD, ULARGE_INTEGER* position) override // only ever at the end
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (position)
            position->QuadPart = m_size;
        return S_OK;
    }
    STDMETHODIMP Stat(STATSTG* info, DWORD) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        *info = {};
        info->type = STGTY_STREAM;
        info->cbSize.QuadPart = m_size;
        return S_OK;
    }
    STDMETHODIMP SetSize(ULARGE_INTEGER) override { return S_OK; }
    STDMETHODIMP Commit(DWORD) override { return S_OK; }
    STDMETHODIMP Revert() override { return S_OK; }
    STDMETHODIMP Read(void*, ULONG, ULONG*) override { return E_NOTIMPL; }
    STDMETHODIMP CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    STDMETHODIMP LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP Clone(IStream**) override { return E_NOTIMPL; }

private:
    std::mutex m_mutex;
    std::vector<char> m_bytes;
    unsigned long long m_size = 0;
};

} // namespace

std::vector<AACSapiVoice> aacSapiVoices()
{
    std::vector<AACSapiVoice> voices;
    ComPtr<ISpObjectTokenCategory> category;
    ComPtr<IEnumSpObjectTokens> tokens;
    if (FAILED(CoCreateInstance(__uuidof(SpObjectTokenCategory), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&category)))
        || FAILED(category->SetId(SPCAT_VOICES, FALSE))
        || FAILED(category->EnumTokens(nullptr, nullptr, &tokens)))
        return voices;

    ComPtr<ISpObjectToken> token;
    while (tokens->Next(1, token.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        LPWSTR id = nullptr;
        if (FAILED(token->GetId(&id)))
            continue;
        AACSapiVoice voice;
        voice.id = id;
        CoTaskMemFree(id);

        ComPtr<ISpDataKey> attributes;
        token->OpenKey(L"Attributes", &attributes);
        voice.name = attribute(attributes.Get(), L"Name");
        if (voice.name.empty())
            voice.name = attribute(token.Get(), nullptr);

        // Hexadecimal, and the first one is the voice's main language
        const unsigned long language = wcstoul(attribute(attributes.Get(), L"Language").c_str(), nullptr, 16);
        wchar_t locale[LOCALE_NAME_MAX_LENGTH] = {};
        if (language && LCIDToLocaleName(language, locale, LOCALE_NAME_MAX_LENGTH, 0))
            voice.locale = locale;

        const std::wstring gender = attribute(attributes.Get(), L"Gender");
        if (_wcsicmp(gender.c_str(), L"Female") == 0)
            voice.gender = AACSapiVoice::Female;
        else if (_wcsicmp(gender.c_str(), L"Male") == 0)
            voice.gender = AACSapiVoice::Male;
        if (!voice.name.empty())
            voices.push_back(voice);
    }
    return voices;
}

struct AACSapiSpeaker::Voice
{
    ComPtr<ISpVoice> sapi;
    std::wstring id;
};

AACSapiSpeaker::AACSapiSpeaker() = default;
AACSapiSpeaker::~AACSapiSpeaker() = default;

bool AACSapiSpeaker::speak(const std::wstring& text, const std::wstring& voiceId, double speed, double pitch,
                           const AACSapiGive& give)
{
    if (!m_voice) {
        auto voice = std::make_unique<Voice>();
        if (FAILED(CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&voice->sapi))))
            return false;
        const ULONGLONG events = SPFEI(SPEI_WORD_BOUNDARY);
        voice->sapi->SetInterest(events, events);
        m_voice = std::move(voice);
    }
    ISpVoice* sapi = m_voice->sapi.Get();
    if (m_voice->id != voiceId) {
        m_voice->id.clear();
        ComPtr<ISpObjectToken> token;
        if (FAILED(CoCreateInstance(__uuidof(SpObjectToken), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&token)))
            || FAILED(token->SetId(nullptr, voiceId.c_str(), FALSE))
            || FAILED(sapi->SetVoice(token.Get())))
            return false;
        m_voice->id = voiceId;
    }

    WAVEFORMATEX format = {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = SampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = SampleRate * 2;

    const ComPtr<SoundCollector> sound = Microsoft::WRL::Make<SoundCollector>();
    ComPtr<ISpStream> stream;
    if (FAILED(CoCreateInstance(__uuidof(SpStream), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&stream)))
        || FAILED(stream->SetBaseStream(sound.Get(), SPDFID_WaveFormatEx, &format))
        || FAILED(sapi->SetOutput(stream.Get(), TRUE)))
        return false;

    // SAPI goes from a third to three times as fast, in 20 steps
    sapi->SetRate(std::clamp(long(std::lround(10 * std::log(speed) / std::log(3.0))), -10L, 10L));

    // It only takes a pitch as a mark in the text, so then signs that look like marks are
    // written out
    const int height = int(std::clamp(std::lround(pitch * 10), -10L, 10L));
    std::wstring marked = height ? L"<pitch absmiddle=\"" + std::to_wstring(height) + L"\"/>" : std::wstring();
    std::vector<int> places(marked.size(), 0); // where each letter was before that
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        const std::wstring sign = !height ? std::wstring(1, c)
            : c == L'<' ? L"&lt;" : c == L'>' ? L"&gt;" : c == L'&' ? L"&amp;" : std::wstring(1, c);
        marked += sign;
        places.insert(places.end(), sign.size(), int(i));
    }

    AACSapiSilence silence;
    // Gives what there is so far
    const auto giveOn = [&]() {
        AACSapiPiece piece;
        piece.sound = sound->take();
        piece.sampleRate = SampleRate;
        silence.shorten(piece.sound, SampleRate);
        SPEVENT event = {};
        while (sapi->GetEvents(1, &event, nullptr) == S_OK) {
            const size_t from = size_t(event.lParam), to = from + size_t(event.wParam);
            if (event.eEventId == SPEI_WORD_BOUNDARY && to > from && to <= places.size())
                piece.words.push_back({ places[from], places[to - 1] - places[from] + 1,
                                        silence.frame(int(event.ullAudioStreamOffset / 2)) });
        }
        return give(piece);
    };

    bool stopped = false;
    bool done = SUCCEEDED(sapi->Speak(marked.c_str(), SPF_ASYNC | (height ? SPF_IS_XML : SPF_IS_NOT_XML), nullptr));
    while (done && !stopped && sapi->WaitUntilDone(10) == S_FALSE)
        stopped = !giveOn();
    if (stopped)
        sapi->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
    else if (done)
        giveOn();

    SPVOICESTATUS status = {};
    if (!stopped && (FAILED(sapi->GetStatus(&status, nullptr)) || FAILED(status.hrLastResult)))
        done = false;
    sapi->SetOutput(nullptr, TRUE);
    if (!done)
        m_voice.reset(); // starts again with a fresh one
    return done;
}

void AACSapiSilence::shorten(std::vector<short>& sound, int sampleRate)
{
    size_t kept = 0;
    for (const short sample : sound) {
        m_quiet = std::abs(int(sample)) < 32 ? m_quiet + 1 : 0;
        ++m_count;
        if (m_quiet <= sampleRate) {
            sound[kept++] = sample;
            continue;
        }
        ++m_removed;
        if (m_quiet == sampleRate + 1)
            m_cuts.push_back({ m_count, 0 });
        m_cuts.back() = { m_count, m_removed };
    }
    sound.resize(kept);
}

int AACSapiSilence::frame(int before) const
{
    int removed = 0;
    for (const Cut& cut : m_cuts)
        if (cut.before <= before)
            removed = cut.removed;
    return before - removed;
}
