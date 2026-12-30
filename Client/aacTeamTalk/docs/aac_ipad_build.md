# Building the app for iPads and iPhones

**Nobody has built it for them yet.** These steps come from the documentation of Qt, zxing-cpp and
TeamTalk. Expect errors the first time, and correct this file as they are fixed.

## What it needs

- A Mac with Xcode 16 or newer.
- CMake 3.21 or newer.
- Qt 6.12, both the macOS and the iOS kit, with Qt Multimedia, Qt Connectivity and Qt Speech.
- zxing-cpp 3, which reads QR codes.
- iPadOS or iOS 18 or newer on the device. Qt 6.12 does not work on older ones.
- To put it on a real iPad, an Apple account in Xcode.

Below, `<repo>` is this repository, `<Qt>` is the Qt folder that has `ios` and `macos` in it, and
`<zxing-cpp>` is its source.

## 1. The TeamTalk library

`.github/workflows/ios.yml` shows what has to be installed first.

```
export TEAMTALK_ROOT=<repo>
cd <repo>/Build
make ios-arm64
```

This makes `Library/TeamTalk_DLL/libTeamTalk5-arm64.a`. For the simulator use
`make ios-x64-simulator`, which makes `libTeamTalk5-x86_64-simulator.a`. FFmpeg and Ogg are left
out, so media files cannot be played into a channel.

## 2. The QR code reader

```
cmake -S <zxing-cpp> -B zxing-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 -DBUILD_SHARED_LIBS=OFF -DZXING_EXAMPLES=OFF -DZXING_WRITERS=OFF -DZXING_C_API=OFF -DZXING_DEPENDENCIES=LOCAL -DZXING_ENABLE_1D=OFF -DZXING_ENABLE_AZTEC=OFF -DZXING_ENABLE_DATAMATRIX=OFF -DZXING_ENABLE_MAXICODE=OFF -DZXING_ENABLE_PDF417=OFF -DCMAKE_INSTALL_PREFIX=<repo>/../zxing-ios-install
cmake --build zxing-ios --config Release
cmake --install zxing-ios --config Release
```

For the simulator add `-DCMAKE_OSX_SYSROOT=iphonesimulator`, and use `x86_64` in place of `arm64`.

## 3. The app

```
<Qt>/ios/bin/qt-cmake -S <repo>/Client/aacTeamTalk -B build-ipad -G Xcode -DZXing_DIR=<repo>/../zxing-ios-install/lib/cmake/ZXing -DAAC_APPLE_APP_ID=<identifier>
cmake --build build-ipad --config Release -- -allowProvisioningUpdates
```

For the simulator add `-DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=x86_64`, and
use another build folder. Qt's simulator libraries are x86_64, so on newer Macs it needs Rosetta.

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

## Not done yet

- Staying connected while another app is in front or the screen is locked.
- Trying it with VoiceOver and Switch Control on a real iPad.
