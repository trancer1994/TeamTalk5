#include "AACVoiceHelperLink.h"

#include "../voicehelper/AACVoiceHelperPipe.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <map>
#include <thread>

namespace {

// Voices that work start within a third of a second. Waiting longer than this for one that
// doesn't would keep somebody from being heard.
constexpr ULONGLONG StuckAfter = 3000;
constexpr ULONGLONG ListWithin = 4000;

// A voice that got stuck twice in a row is left alone for a while, and longer each time, so that
// not every message has to wait for it.
struct Stuck {
    int times = 0;
    ULONGLONG until = 0;
};
std::mutex stuckMutex;
std::map<std::wstring, Stuck> stuck;

std::wstring helperFile()
{
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, &path[0], DWORD(path.size())));
    return path.substr(0, path.find_last_of(L'\\') + 1) + L"AACVoiceHelper.exe";
}

} // namespace

struct AACVoiceHelperLink::Helper
{
    struct Message {
        AACHelperMessage kind;
        AACHelperData data;
    };

    HANDLE process = nullptr;
    HANDLE toHelper = nullptr;
    HANDLE fromHelper = nullptr;
    std::thread reader;

    std::mutex mutex;
    std::condition_variable changed;
    std::deque<Message> messages;
    bool gone = false;
    int busyWith = 0;        // how many messages it hasn't finished
    ULONGLONG lastHeard = 0; // or when it was asked, if it had nothing to do before that

    bool start()
    {
        const std::wstring file = helperFile();
        SECURITY_ATTRIBUTES inherited = { sizeof(inherited), nullptr, TRUE };
        HANDLE in = nullptr, out = nullptr;
        if (!CreatePipe(&in, &toHelper, &inherited, 0))
            return false;
        if (!CreatePipe(&fromHelper, &out, &inherited, 1024 * 1024)) {
            CloseHandle(in);
            return false;
        }
        SetHandleInformation(toHelper, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(fromHelper, HANDLE_FLAG_INHERIT, 0);

        // It gets these two handles and no others of the app
        HANDLE both[2] = { in, out };
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        std::vector<char> list(size);
        STARTUPINFOEXW info = {};
        info.StartupInfo.cb = sizeof(info);
        info.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_FORCEOFFFEEDBACK;
        info.StartupInfo.hStdInput = in;
        info.StartupInfo.hStdOutput = out;
        info.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list.data());
        PROCESS_INFORMATION made = {};
        bool started = InitializeProcThreadAttributeList(info.lpAttributeList, 1, 0, &size);
        if (started) {
            started = UpdateProcThreadAttribute(info.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                both, sizeof(both), nullptr, nullptr)
                && CreateProcessW(file.c_str(), nullptr, nullptr, nullptr, TRUE,
                                  EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr,
                                  &info.StartupInfo, &made);
            DeleteProcThreadAttributeList(info.lpAttributeList);
        }
        CloseHandle(in);
        CloseHandle(out);
        if (!started)
            return false;
        CloseHandle(made.hThread);
        process = made.hProcess;
        reader = std::thread([this]() { read(); });
        return true;
    }

    ~Helper()
    {
        // Without this it ends by itself, after it has stopped the voice properly
        if (toHelper)
            CloseHandle(toHelper);
        if (reader.joinable()) {
            do
                CancelSynchronousIo(reader.native_handle());
            while (WaitForSingleObject(reader.native_handle(), 5) == WAIT_TIMEOUT);
            reader.join();
        }
        for (HANDLE handle : { process, fromHelper })
            if (handle)
                CloseHandle(handle);
    }

    void read()
    {
        Message message = {};
        while (aacPipeRead(fromHelper, message.kind, message.data)) {
            std::lock_guard<std::mutex> lock(mutex);
            lastHeard = GetTickCount64();
            if (message.kind == AACHelperMessage::Done)
                --busyWith;
            messages.push_back(std::move(message));
            message = {};
            changed.notify_all();
        }
        std::lock_guard<std::mutex> lock(mutex);
        gone = true;
        changed.notify_all();
    }

    // Waits a moment for the next message
    bool next(Message& message)
    {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait_for(lock, std::chrono::milliseconds(10), [this]() { return gone || !messages.empty(); });
        if (messages.empty())
            return false;
        message = std::move(messages.front());
        messages.pop_front();
        return true;
    }

    // Nothing more will come
    bool dead()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return gone && messages.empty();
    }

    bool isStuck()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return busyWith > 0 && messages.empty() && GetTickCount64() - lastHeard > StuckAfter;
    }

    void asked()
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (busyWith++ == 0)
            lastHeard = GetTickCount64();
    }
};

AACVoiceHelperLink::AACVoiceHelperLink() = default;
AACVoiceHelperLink::~AACVoiceHelperLink() = default;

AACVoiceHelperLink::Helper* AACVoiceHelperLink::helper()
{
    if (m_helper && m_helper->dead())
        m_helper.reset();
    if (!m_helper) {
        auto made = std::make_unique<Helper>();
        if (made->start())
            m_helper = std::move(made);
    }
    return m_helper.get();
}

std::vector<AACVoiceHelperLink::Voice> AACVoiceHelperLink::voices()
{
    std::vector<Voice> found;
    Helper* to = helper();
    if (!to || !aacPipeWrite(to->toHelper, AACHelperMessage::List, {}))
        return found;
    const ULONGLONG from = GetTickCount64();
    while (!to->dead() && GetTickCount64() - from < ListWithin) {
        Helper::Message message = {};
        if (!to->next(message))
            continue;
        if (message.kind == AACHelperMessage::ListEnd)
            return found;
        if (message.kind != AACHelperMessage::Voice)
            continue;
        Voice one;
        one.system = message.data.takeInt();
        one.voice.id = message.data.takeText();
        one.voice.name = message.data.takeText();
        one.voice.locale = message.data.takeText();
        one.voice.gender = message.data.takeInt();
        found.push_back(one);
    }
    m_helper.reset(); // something in the list gets stuck, but what came before it can be used
    return found;
}

bool AACVoiceHelperLink::speak(int system, const std::wstring& text, const std::wstring& voiceId, double speed,
                               double pitch, const AACSapiGive& give)
{
    const auto failed = [&]() {
        TerminateProcess(m_helper->process, 0);
        m_helper.reset();
        std::lock_guard<std::mutex> lock(stuckMutex);
        Stuck& now = stuck[voiceId];
        if (++now.times >= 2)
            now.until = GetTickCount64() + (30000ull << std::min(now.times - 2, 6));
        return false;
    };
    {
        std::lock_guard<std::mutex> lock(stuckMutex);
        const auto known = stuck.find(voiceId);
        if (known != stuck.end() && GetTickCount64() < known->second.until)
            return false;
    }

    AACHelperData data;
    const int number = ++m_number;
    data.add(number);
    data.add(system);
    data.add(voiceId);
    data.add(text);
    data.add(speed);
    data.add(pitch);
    Helper* to = helper();
    if (!to)
        return false;
    to->asked();
    if (!aacPipeWrite(to->toHelper, AACHelperMessage::Speak, data))
        return failed();

    for (;;) {
        Helper::Message message = {};
        if (!to->next(message)) {
            if (to->dead() || to->isStuck())
                return failed();
            if (!give({})) {
                aacPipeWrite(to->toHelper, AACHelperMessage::Cancel, {});
                return true;
            }
            continue;
        }
        if (message.data.takeInt() != number)
            continue; // from one that was cut off
        if (message.kind == AACHelperMessage::Done) {
            const bool worked = message.data.takeInt() != 0;
            if (worked) {
                std::lock_guard<std::mutex> lock(stuckMutex);
                stuck.erase(voiceId);
            }
            return worked;
        }
        if (message.kind != AACHelperMessage::Piece)
            continue;
        AACSapiPiece piece;
        piece.sampleRate = message.data.takeInt();
        const int words = message.data.takeInt();
        if (words < 0 || size_t(words) > message.data.left() / sizeof(AACSapiWord))
            return failed();
        piece.words.resize(size_t(words));
        message.data.take(piece.words.data(), piece.words.size() * sizeof(AACSapiWord));
        piece.sound.resize(message.data.left() / sizeof(short));
        message.data.take(piece.sound.data(), piece.sound.size() * sizeof(short));
        if (!give(piece)) {
            aacPipeWrite(to->toHelper, AACHelperMessage::Cancel, {});
            return true;
        }
    }
}
