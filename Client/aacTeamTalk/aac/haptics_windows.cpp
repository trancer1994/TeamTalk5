#include <windows.h>
#include <Xinput.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Haptics.h>
#include <winrt/Windows.Gaming.Input.h>

namespace HapticBackend_Windows {

// ---------------------------
// XInput rumble (gamepads)
// ---------------------------
static bool hasMotors(int slot)
{
    XINPUT_CAPABILITIES can = {};
    return XInputGetCapabilities(DWORD(slot), 0, &can) == ERROR_SUCCESS
        && (can.Vibration.wLeftMotorSpeed || can.Vibration.wRightMotorSpeed);
}

// False when there is no controller, or it has nothing to vibrate with. Windows accepts a
// vibration for those too. It is sent all the same, as some drivers do not say what they can do.
bool perform(int strength, int slot)
{
    WORD level = (strength == 1 ? 15000 :
                  strength == 2 ? 30000 :
                                  45000);

    XINPUT_VIBRATION vib;
    ZeroMemory(&vib, sizeof(vib));
    vib.wLeftMotorSpeed  = level;
    vib.wRightMotorSpeed = level;

    if (XInputSetState(DWORD(slot), &vib) != ERROR_SUCCESS)
        return false;

    // The end of this one must not cut a newer one short
    static int newest[XUSER_MAX_COUNT] = {};
    const int mine = slot >= 0 && slot < int(XUSER_MAX_COUNT) ? ++newest[slot] : 0;
    QTimer::singleShot(40, [slot, mine](){
        if (mine && newest[slot] != mine)
            return;
        XINPUT_VIBRATION stop = {0, 0};
        XInputSetState(DWORD(slot), &stop);
    });
    return hasMotors(slot);
}

// ---------------------------
// WinRT haptics (Surface trackpads, actuators)
// ---------------------------
bool performWinRT(int strength)
{
    using namespace winrt;
    using namespace winrt::Windows::Gaming::Input;

    // Qt has normally done this already, and then it is an error to do it differently
    static const bool ready = []() {
        try {
            init_apartment(apartment_type::single_threaded);
        } catch (const hresult_error&) {
        }
        return true;
    }();
    Q_UNUSED(ready);

    // Something that cannot vibrate must never stop the app
    try {
    for (auto const& c : RawGameController::RawGameControllers())
    for (auto const& simple : c.SimpleHapticsControllers()) {
        auto feedbacks = simple.SupportedFeedback();
        if (feedbacks.Size() == 0)
            continue;

        auto fb = feedbacks.GetAt(0);

        double amp = 0.5;
        if (strength == 1) amp = 0.3;
        if (strength == 2) amp = 0.6;
        if (strength == 3) amp = 1.0;

        simple.SendHapticFeedbackForDuration(fb, amp, std::chrono::milliseconds(30));
        return true;
    }
    } catch (const hresult_error&) {
    }

    return false;
}

} // namespace HapticBackend_Windows
