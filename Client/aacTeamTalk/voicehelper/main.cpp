// AACVoiceHelper: speaks with voices that are only made for 32-bit programs.
//
// A 64-bit program can't load those voices, so the app starts this small 32-bit one, without a
// window, and gets the sound from it. The app plays the sound itself, so it goes wherever the
// person chose. A voice that gets stuck only stops this program, never the app.
//
// It has SAPI 5 voices, and SAPI 4 ones from the days of Windows 95 and 98.

#include "AACSapi4Voices.h"
#include "AACSapiVoices.h"
#include "AACVoiceHelperPipe.h"

#include <atomic>
#include <deque>
#include <thread>

namespace {

struct Request {
    AACHelperMessage kind;
    AACHelperData data;
    int turn;
};

std::mutex mutex;
std::deque<Request> requests;
std::atomic<int> turn { 0 }; // goes up with every request, so that older ones stop
std::atomic<bool> quit { false };
HANDLE news = nullptr;

void sendVoices(HANDLE out, int system, const std::vector<AACSapiVoice>& voices)
{
    for (const AACSapiVoice& voice : voices) {
        AACHelperData data;
        data.add(system);
        data.add(voice.id);
        data.add(voice.name);
        data.add(voice.locale);
        data.add(voice.gender);
        aacPipeWrite(out, AACHelperMessage::Voice, data);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    // A voice that crashes must not show a message that nobody can see or close
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(in) != FILE_TYPE_PIPE || GetFileType(out) != FILE_TYPE_PIPE)
        return 1; // only the app can use this

    // Some voices start programs of their own, and those must not keep the app waiting
    SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);

    news = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::thread([in]() {
        AACHelperMessage kind = {};
        AACHelperData data;
        while (aacPipeRead(in, kind, data)) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                requests.push_back({ kind, data, ++turn });
            }
            SetEvent(news);
        }
        // The app needs this no more. The voice is stopped properly, because some don't work for a
        // while after they were cut off by force. One that is stuck doesn't get to stay, though.
        quit = true;
        ++turn;
        SetEvent(news);
        Sleep(2000);
        TerminateProcess(GetCurrentProcess(), 0);
    }).detach();

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); // SAPI 4 needs it like this
    auto newer = std::make_unique<AACSapiSpeaker>();
    auto older = std::make_unique<AACSapi4Speaker>();
    while (!quit) {
        MsgWaitForMultipleObjects(1, &news, FALSE, INFINITE, QS_ALLINPUT);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        while (!quit) {
            Request request;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (requests.empty())
                    break;
                request = std::move(requests.front());
                requests.pop_front();
            }

            if (request.kind == AACHelperMessage::List) {
                sendVoices(out, AACHelperSapi5, aacSapiVoices());
                sendVoices(out, AACHelperSapi4, aacSapi4Voices());
                aacPipeWrite(out, AACHelperMessage::ListEnd, {});
            } else if (request.kind == AACHelperMessage::Speak) {
                const int number = request.data.takeInt();
                const int system = request.data.takeInt();
                const std::wstring voice = request.data.takeText();
                const std::wstring text = request.data.takeText();
                const double speed = request.data.takeDouble();
                const double pitch = request.data.takeDouble();

                const AACSapiGive give = [&](const AACSapiPiece& piece) {
                    if (turn != request.turn)
                        return false;
                    if (piece.sound.empty() && piece.words.empty())
                        return true;
                    AACHelperData data;
                    data.add(number);
                    data.add(piece.sampleRate);
                    data.add(int(piece.words.size()));
                    data.add(piece.words.data(), piece.words.size() * sizeof(AACSapiWord));
                    data.add(piece.sound.data(), piece.sound.size() * sizeof(short));
                    return aacPipeWrite(out, AACHelperMessage::Piece, data);
                };
                const bool worked = turn != request.turn ? true
                    : system == AACHelperSapi4 ? older->speak(text, voice, speed, pitch, give)
                                               : newer->speak(text, voice, speed, pitch, give);
                AACHelperData data;
                data.add(number);
                data.add(int(worked));
                aacPipeWrite(out, AACHelperMessage::Done, data);
            }
        }
    }
    newer.reset();
    older.reset();
    TerminateProcess(GetCurrentProcess(), 0); // not every voice can cope with a normal end
    return 0;
}
