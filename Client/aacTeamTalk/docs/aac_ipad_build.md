# Building the app for iPads and iPhones

**Nobody has built it for them yet.** These steps come from the documentation of Qt, zxing-cpp and
TeamTalk. Expect errors the first time, and correct this file as they are fixed.

`.github/workflows/aac-ipad.yml` does the same on GitHub's Macs when changes to the app or
the library are pushed to `feature/aac-profiles`, without signing the app. If it fails, the errors are on the page of that build.

## What it needs

- A Mac with Xcode 16 or newer.
- CMake 3.21 or newer.
- Qt 6.12 for macOS and for iOS, with Qt Multimedia, Qt Connectivity and Qt Speech. Qt for iOS
  comes in three parts since 6.12: one for real devices, one for the simulator on a Mac with an
  Apple chip (arm64), and one for the simulator on a Mac with an Intel chip (x86_64).
- zxing-cpp 3, which reads QR codes.
- iPadOS or iOS 18 or newer on the device. Qt 6.12 does not work on older ones.
- To put it on a real iPad, an Apple account in Xcode.

Below, `<repo>` is this repository, `<Qt for iOS>` is the folder of the part of Qt that is used,
the one with `bin/qt-cmake` in it, and `<zxing-cpp>` is its source.

## 1. The TeamTalk library

`.github/workflows/ios.yml` shows what has to be installed first.

```
export TEAMTALK_ROOT=<repo>
cd <repo>/Build
make ios-arm64
```

This makes `Library/TeamTalk_DLL/libTeamTalk5-arm64.a`. For the simulator use
`make ios-arm64-simulator` on a Mac with an Apple chip, or `make ios-x64-simulator` on one with an
Intel chip. FFmpeg and Ogg are left out, so media files cannot be played into a channel.

## 2. The QR code reader

```
cmake -S <zxing-cpp> -B zxing-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 -DBUILD_SHARED_LIBS=OFF -DZXING_EXAMPLES=OFF -DZXING_WRITERS=OFF -DZXING_C_API=OFF -DZXING_DEPENDENCIES=LOCAL -DZXING_ENABLE_1D=OFF -DZXING_ENABLE_AZTEC=OFF -DZXING_ENABLE_DATAMATRIX=OFF -DZXING_ENABLE_MAXICODE=OFF -DZXING_ENABLE_PDF417=OFF -DCMAKE_INSTALL_PREFIX=<repo>/../zxing-ios-install
cmake --build zxing-ios --config Release
cmake --install zxing-ios --config Release
```

For the simulator add `-DCMAKE_OSX_SYSROOT=iphonesimulator`. On a Mac with an Intel chip also use
`x86_64` in place of `arm64`.

## 3. The app

```
<Qt for iOS>/bin/qt-cmake -S <repo>/Client/aacTeamTalk -B build-ipad -G Xcode -DZXing_DIR=<repo>/../zxing-ios-install/lib/cmake/ZXing -DAAC_APPLE_APP_ID=<identifier>
cmake --build build-ipad --config Release -- -allowProvisioningUpdates
```

For the simulator use its own part of Qt and another build folder, and add
`-DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64`, or `x86_64` on a Mac with an
Intel chip.

`AAC_APPLE_APP_ID` is what Apple knows the app by. It belongs to the account of whoever publishes
the app. The one it has without this, `com.example.teamtalk.aac`, is only for trying the build.

## What is different there

- Sip and puff devices over USB and serial ports are left out (`AAC_USB_DEVICES`). Devices that
  work as a keyboard or mouse do not need them.
- `apple/Info-iOS.plist.in` has the app's details. Macs use `apple/Info.plist.in`. The sentences
  that say why the app needs the camera, the microphone, Bluetooth and the network are in both.
- The app turns every way up, because an iPad may be fixed to a wheelchair or a stand.
- The start-up screen is Qt's own. It is blank and still, and light or dark like the system.
- The icon is TeamTalk's own, from `../iTeamTalk`.
- People stay in their channel while another app is in front or the display is locked. See
  "Sound in the background" below.

## Sound in the background

`aac/backend/AACBackgroundSound` decides what happens, and is compiled on every system.
`aac/backend/soundsession_ios.mm` is the part that talks to iPadOS, so only a Mac can compile it.

- `UIBackgroundModes` is `audio` and nothing else. `voip` is for apps that ring like a phone.
- The microphone and speakers are only kept in the background while people are in a channel or on the
  way back to it. The TeamTalk library keeps the microphone open there even when it is turned off in
  the app, so the system's orange dot shows all that time.
- The microphone stays as they left it. If it is on, the app says so once when they leave the app.
- After a phone call, Siri or an alarm the sound comes back, but the microphone is off until they turn
  it on again, and the app tells them.
- Other apps can be heard at the same time. The TeamTalk library, Qt and the voice share one sound
  session, and each may change it, so the app puts it back when that happens.
- In the background only problems are spoken, and messages if "Speak incoming messages" is on. The same
  rules count as in the app, so private ones are not read out while the microphone is on.
- If the connection is lost there, the app asks the system for time to reconnect, usually about half a
  minute. If that is not enough, it reconnects when they come back. "Reconnect automatically" has to be
  on for both.
- Closing the app by swiping it away disconnects.

## Loudspeaker, earpiece and echo

- An iPhone would play the channel and the app's voice through its quiet earpiece. `AACSoundSession`
  asks for the loudspeaker whenever the sound is going to the earpiece, so also after a call, and
  never while headphones or Bluetooth are used. iPads have no earpiece.
- "Use the earpiece", in AAC Settings under Communication, is only shown on iPhones and off at first.
  Presets and Reset leave it as it is.
- When headphones are unplugged, a private message that is being read out stops, and those that wait
  only say who wrote.
- `AACSoundDevices` uses Apple's own echo removal (`TT_SOUNDDEVICE_ID_VOICEPREPROCESSINGIO`), as
  TeamTalk's own app does. If it can't be opened, the app goes on without echo removal.

## Not done yet

- Trying sound in the background on a real iPad and iPhone: another app in front, a locked display, a
  phone call answered and refused, Siri, an alarm, headphones unplugged, music playing, losing the
  network, being removed from the channel, and closing the cover of an iPad.
- Trying the loudspeaker, "Use the earpiece", headphones and Bluetooth on a real iPhone: plugging in,
  unplugging, and after a call.
- Trying echo removal on a real iPad and iPhone: whether others still hear themselves, whether music,
  VoiceOver or the app's own voice get quieter, and how music in a channel sounds.
- The same for Android.
- Trying it with VoiceOver and Switch Control on a real iPad.
