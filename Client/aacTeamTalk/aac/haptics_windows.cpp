#include <windows.h>
#include <Xinput.h>
#pragma comment(lib, "Xinput9_1_0.lib")

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Haptics.h>
#include <winrt/Windows.Gaming.Input.h>

namespace HapticBackend_Windows {

// ---------------------------
// XInput rumble (gamepads)
// ---------------------------
// False when there is no controller to vibrate
bool perform(int strength)
{
    WORD level = (strength == 1 ? 15000 :
                  strength == 2 ? 30000 :
                                  45000);

    XINPUT_VIBRATION vib;
    ZeroMemory(&vib, sizeof(vib));
    vib.wLeftMotorSpeed  = level;
    vib.wRightMotorSpeed = level;

    if (XInputSetState(0, &vib) != ERROR_SUCCESS)
        return false;

    QTimer::singleShot(40, [](){
        XINPUT_VIBRATION stop = {0, 0};
        XInputSetState(0, &stop);
    });
    return true;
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
