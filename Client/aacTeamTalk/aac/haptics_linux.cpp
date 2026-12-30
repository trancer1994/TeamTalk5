#include <QDir>
#include <QElapsedTimer>
#include <QFile>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace HapticBackend_Linux {

static int controller = -1; // stays open, because closing it would end the vibration
static ff_effect effect = {};

static bool canVibrate(int device)
{
    constexpr int bits = 8 * sizeof(unsigned long);
    unsigned long features[FF_MAX / bits + 1] = {};
    return ioctl(device, EVIOCGBIT(EV_FF, sizeof(features)), features) >= 0
        && ((features[FF_RUMBLE / bits] >> (FF_RUMBLE % bits)) & 1);
}

// Looking opens every keyboard, mouse and controller, so it is not done for each key press
static bool findController()
{
    static QElapsedTimer sinceLooking;
    if (sinceLooking.isValid() && sinceLooking.elapsed() < 3000)
        return false;
    sinceLooking.start();

    const QDir devices(QStringLiteral("/dev/input"));
    const QStringList names = devices.entryList({QStringLiteral("event*")}, QDir::System);
    for (const QString& name : names) {
        const int device = open(QFile::encodeName(devices.filePath(name)).constData(),
                                O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (device < 0)
            continue;
        if (canVibrate(device)) {
            controller = device;
            effect = {};
            effect.type = FF_RUMBLE;
            effect.id = -1; // a new one. Linux gives it its number.
            effect.replay.length = 40; // ms. Linux stops it, so the app never waits.
            return true;
        }
        close(device);
    }
    return false;
}

static bool vibrate(int strength)
{
    // The same as on Windows
    const quint16 level = strength == 1 ? 15000 : strength == 2 ? 30000 : 45000;
    effect.u.rumble.strong_magnitude = level;
    effect.u.rumble.weak_magnitude = level;
    if (ioctl(controller, EVIOCSFF, &effect) < 0)
        return false;

    input_event play = {};
    play.type = EV_FF;
    play.code = quint16(effect.id);
    play.value = 1;
    return write(controller, &play, sizeof(play)) == ssize_t(sizeof(play));
}

// False when there is no controller that can vibrate
bool perform(int strength)
{
    if (controller >= 0) {
        if (vibrate(strength))
            return true;
        close(controller); // it has probably been unplugged
        controller = -1;
    }
    return findController() && vibrate(strength);
}

}
