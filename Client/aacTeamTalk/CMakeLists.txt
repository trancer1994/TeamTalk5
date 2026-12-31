cmake_minimum_required(VERSION 3.21)

# TeamTalk client with the AAC-native interface.
#
# This replaces the old interface in ../qtTeamTalk and is what a normal build
# of the repository produces. To build the old interface instead, configure
# the repository with -DTEAMTALK_OLD_INTERFACE=ON.
#
# It can also be configured on its own:
#
#   cmake -S Client/aacTeamTalk -B build-aac -DCMAKE_PREFIX_PATH=<Qt 6 folder>
#
# That needs the TeamTalk 5 library (TeamTalk5.dll/.lib or equivalent) in
# Library/TeamTalk_DLL, or its path given as -DTEAMTALK5_LIBRARY=<file>.
#
# For iPads and iPhones see docs/aac_ipad_build.md.

project (AACTeamTalk VERSION 0.1.0 LANGUAGES CXX)

set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_AUTOMOC ON)
set (CMAKE_AUTORCC ON)

# Sip/puff devices that connect over USB or a serial port. Qt SerialPort and hidapi do not work on
# iPads and iPhones. Devices that work as a keyboard or mouse do not need them.
if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set (AAC_USB_DEVICES_DEFAULT OFF)
else()
  set (AAC_USB_DEVICES_DEFAULT ON)
endif()
option (AAC_USB_DEVICES "Sip/puff devices over USB and serial ports" ${AAC_USB_DEVICES_DEFAULT})

find_package (Qt6 COMPONENTS
  Widgets Xml Network Multimedia Sql Bluetooth)
if (AAC_USB_DEVICES)
  find_package (Qt6 COMPONENTS SerialPort)
  find_package (hidapi)
endif()

# On Windows the app makes its own speech. Elsewhere Qt does it, for now.
if (NOT WIN32)
  find_package (Qt6 REQUIRED COMPONENTS TextToSpeech)
endif()

# Reads QR codes: https://github.com/zxing-cpp/zxing-cpp, version 3 or newer. The app only needs
# ZXING_READERS and ZXING_ENABLE_QRCODE.
find_package (ZXing 3)

if (NOT Qt6_FOUND OR NOT ZXing_FOUND OR (AAC_USB_DEVICES AND NOT hidapi_FOUND))
  if (CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    message (FATAL_ERROR "The TeamTalk client needs Qt 6, hidapi and zxing-cpp")
  endif()
  # Let the rest of the repository build without the client
  message (WARNING "Skipping the TeamTalk client, which needs Qt 6, hidapi and zxing-cpp")
  return()
endif()

# Only for license.h, which has the TeamTalk registration.
# Nothing else of the old interface is used, and none of it is built here.
set (STANDARD_CLIENT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../qtTeamTalk)
set (TEAMTALK_DLL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../Library/TeamTalk_DLL)

# Not listed because nothing uses them yet: aac/StateMachine,
# aac/aac_grid_model, aac/ui/controller, aac/ui/events, AACDangerDialog,
# AACSettingsPanel, AACSettingsPanelHeader, AACSLPOverlay,
# AACSemanticNavigationScreen, AACSipPuffMappingScreen,
# DeepWellButton, MessageBubble,
# NicknameScreen and models/serverentry.h. Add them here when they are used.
# AACFramework.cpp includes the haptics files for Windows and Android. The others are further down.
set (AAC_SOURCES
  aac/AACAccessibleControls.cpp
  aac/AACAccessibleControls.h
  aac/AACComboBox.cpp
  aac/AACComboBox.h
  aac/AACFocusManager.cpp
  aac/AACFocusManager.h
  aac/AACFramework.cpp
  aac/AACFramework.h
  aac/AACInputController.cpp
  aac/AACInputController.h
  aac/AACSpeechSound.cpp
  aac/AACSpeechSound.h
  aac/channelinfo.h
  aac/events.h
  aac/backend/AACSoundDevices.cpp
  aac/backend/AACSoundDevices.h
  aac/backend/AACTeamTalk.h
  aac/backend/BackendAdapter.cpp
  aac/backend/BackendAdapter.h
  aac/backend/BackendEvents.h
  aac/backend/BackendState.h
  aac/backend/AACBackgroundSound.cpp
  aac/backend/AACBackgroundSound.h
  aac/backend/AACSoundSession.h
  aac/backend/StateMachine.cpp
  aac/backend/StateMachine.h
  aac/backend/Hardware/BleScanner.cpp
  aac/backend/Hardware/BleScanner.h
  aac/backend/Hardware/HidReport.h
  aac/backend/Hardware/SipPuffBle.cpp
  aac/backend/Hardware/SipPuffBle.h
  aac/backend/Hardware/SipPuffHidDevice.h
  aac/backend/Hardware/SipPuffManager.cpp
  aac/backend/Hardware/SipPuffManager.h
  aac/backend/Hardware/SipPuffQtDevice.cpp
  aac/backend/Hardware/SipPuffQtDevice.h
  aac/backend/Hardware/SipPuffSerial.h
  aac/backend/Hardware/SipPuffThread.cpp
  aac/backend/Hardware/SipPuffThread.h
  aac/core/AACKeyboardLanguages.cpp
  aac/core/AACKeyboardLanguages.h
  aac/core/AACTranslations.cpp
  aac/core/AACTranslations.h
  aac/core/AACMessageCodec.cpp
  aac/core/AACMessageCodec.h
  aac/core/AACProfile.h
  aac/core/AACProfileConfigTable.h
  aac/core/AACRole.h
  aac/core/AACSetupConfig.h
  aac/models/AACMessage.h
  aac/models/serverinfo.h
  aac/models/serverroute.h
  aac/services/AACLinkReceiver.cpp
  aac/services/AACLinkReceiver.h
  aac/services/serverservice.cpp
  aac/services/serverservice.h
  aac/services/discovery/aac_server_discovery.cpp
  aac/services/discovery/aac_server_discovery.h
  aac/services/discovery/aac_server_discovery_model.cpp
  aac/services/discovery/aac_server_discovery_model.h
  aac/storage/aacstorage.cpp
  aac/storage/aacstorage.h
  aac/ui/AAC.h
  aac/ui/AACAudioEngine.cpp
  aac/ui/AACAudioEngine.h
  aac/ui/AACBookmarkManagerScreen.cpp
  aac/ui/AACBookmarkManagerScreen.h
  aac/ui/AACCommunicationMethodScreen.cpp
  aac/ui/AACCommunicationMethodScreen.h
  aac/ui/AACConversationRecorder.cpp
  aac/ui/AACConversationRecorder.h
  aac/ui/AACConversationRecorderItem.cpp
  aac/ui/AACConversationRecorderItem.h
  aac/ui/AACConversationRecorderViewer.cpp
  aac/ui/AACConversationRecorderViewer.h
  aac/ui/AACConversationSummaryScreen.cpp
  aac/ui/AACConversationSummaryScreen.h
  aac/ui/AACEarconRouter.cpp
  aac/ui/AACEarconRouter.h
  aac/ui/AACElementMetadata.h
  aac/ui/AACElementRegistry.h
  aac/ui/AACEventMetadataScreen.cpp
  aac/ui/AACEventMetadataScreen.h
  aac/ui/AACEventSeekButton.cpp
  aac/ui/AACEventSeekButton.h
  aac/ui/AACCalibrateScreen.cpp
  aac/ui/AACCalibrateScreen.h
  aac/ui/AACTeachBreathsScreen.cpp
  aac/ui/AACTeachBreathsScreen.h
  aac/ui/AACChangeValueScreen.cpp
  aac/ui/AACChangeValueScreen.h
  aac/ui/AACEventKeysScreen.cpp
  aac/ui/AACEventKeysScreen.h
  aac/ui/AACExportOptionsScreen.cpp
  aac/ui/AACExportOptionsScreen.h
  aac/ui/AACJumpHistoryScreen.cpp
  aac/ui/AACJumpHistoryScreen.h
  aac/ui/AACJumpLastAudioFrameButton.cpp
  aac/ui/AACJumpLastAudioFrameButton.h
  aac/ui/AACJumpLastMessageButton.cpp
  aac/ui/AACJumpLastMessageButton.h
  aac/ui/AACKeepSettingScreen.cpp
  aac/ui/AACKeepSettingScreen.h
  aac/ui/AACLearnSwitchesScreen.cpp
  aac/ui/AACLearnSwitchesScreen.h
  aac/ui/AACMenuScreen.cpp
  aac/ui/AACMenuScreen.h
  aac/ui/AACShareServerScreen.cpp
  aac/ui/AACShareServerScreen.h
  aac/ui/AACSwitchAccountScreen.cpp
  aac/ui/AACSwitchAccountScreen.h
  aac/ui/AACSetupHelp.cpp
  aac/ui/AACSetupHelp.h
  aac/ui/AACSwitchActivationMethodScreen.cpp
  aac/ui/AACSwitchActivationMethodScreen.h
  aac/ui/AACKeyButton.cpp
  aac/ui/AACKeyButton.h
  aac/ui/AACKeyboardScreen.cpp
  aac/ui/AACKeyboardScreen.h
  aac/ui/AACMainScreen.cpp
  aac/ui/AACMainScreen.h
  aac/ui/AACMainWindow.cpp
  aac/ui/AACMainWindow.h
  aac/ui/AACMessageBar.cpp
  aac/ui/AACMessageBar.h
  aac/ui/AACMessageHistoryEvent.h
  aac/ui/AACMessageHistoryItem.cpp
  aac/ui/AACMessageHistoryItem.h
  aac/ui/AACMessageHistoryViewer.cpp
  aac/ui/AACMessageHistoryViewer.h
  aac/ui/AACPagedArea.cpp
  aac/ui/AACPagedArea.h
  aac/ui/AACPredictionEngine.cpp
  aac/ui/AACPredictionEngine.h
  aac/ui/AACPredictiveStrip.cpp
  aac/ui/AACPredictiveStrip.h
  aac/ui/AACRecordingFile.cpp
  aac/ui/AACRecordingFile.h
  aac/ui/AACReplayLastNScreen.cpp
  aac/ui/AACReplayLastNScreen.h
  aac/ui/AACSaveScreen.cpp
  aac/ui/AACSaveScreen.h
  aac/ui/AACScreenBase.cpp
  aac/ui/AACScreenBase.h
  aac/ui/AACSemanticLook.h
  aac/ui/AACSemanticTimelineScreen.cpp
  aac/ui/AACSemanticTimelineScreen.h
  aac/ui/AACSettingsScreen.cpp
  aac/ui/AACSettingsScreen.h
  aac/ui/AACSetupSummaryScreen.cpp
  aac/ui/AACSetupSummaryScreen.h
  aac/ui/AACSipPuffConfigScreen.cpp
  aac/ui/AACSipPuffConfigScreen.h
  aac/ui/AACSlider.cpp
  aac/ui/AACSlider.h
  aac/ui/AACSpeechSettingsScreen.cpp
  aac/ui/AACSpeechSettingsScreen.h
  aac/ui/AACSymbolButton.cpp
  aac/ui/AACSymbolButton.h
  aac/ui/AACSymbolGridScreen.cpp
  aac/ui/AACSymbolGridScreen.h
  aac/ui/AACTextBar.cpp
  aac/ui/AACTextBar.h
  aac/ui/AACTextField.cpp
  aac/ui/AACTextField.h
  aac/ui/AACTitleBar.cpp
  aac/ui/AACTitleBar.h
  aac/ui/AACToggle.cpp
  aac/ui/AACToggle.h
  aac/ui/AACTypingMethodScreen.cpp
  aac/ui/AACTypingMethodScreen.h
  aac/ui/AACVocabularyManager.cpp
  aac/ui/AACVocabularyManager.h
  aac/ui/AACVocabularyScreen.cpp
  aac/ui/AACVocabularyScreen.h
  aac/ui/AACWaveformPreview.cpp
  aac/ui/AACWaveformPreview.h
  aac/ui/AppSettingsScreen.cpp
  aac/ui/AppSettingsScreen.h
  aac/ui/ChannelListScreen.cpp
  aac/ui/ChannelListScreen.h
  aac/ui/ConnectScreen.cpp
  aac/ui/ConnectScreen.h
  aac/ui/ConnectingScreen.cpp
  aac/ui/ConnectingScreen.h
  aac/ui/InChannelScreen.cpp
  aac/ui/InChannelScreen.h
  aac/ui/AACMessageLog.cpp
  aac/ui/AACMessageLog.h
  aac/ui/UserListWidget.cpp
  aac/ui/UserListWidget.h
  aac/ui/connect/AACServerDiscoveryScreen.cpp
  aac/ui/connect/AACServerDiscoveryScreen.h
  aac/ui/connect/ConnectionHubScreen.cpp
  aac/ui/connect/ConnectionHubScreen.h
  aac/ui/connect/AACCodeCamera.cpp
  aac/ui/connect/AACCodeCamera.h
  aac/ui/connect/QRScannerScreen.cpp
  aac/ui/connect/QRScannerScreen.h
  aac/ui/AACPasswordToggle.cpp
  aac/ui/AACPasswordToggle.h
  aac/ui/session/ChannelPasswordScreen.cpp
  aac/ui/session/ChannelPasswordScreen.h
)

if (AAC_USB_DEVICES)
  list (APPEND AAC_SOURCES
    aac/backend/Hardware/HidReader.cpp
    aac/backend/Hardware/HidReader.h
    aac/backend/Hardware/SipPuffHidDevice.cpp
    aac/backend/Hardware/SipPuffSerial.cpp)
endif()

if (WIN32)
  # The older voices of Windows, and the link to AACVoiceHelper
  list (APPEND AAC_SOURCES
    aac/AACSapiVoices.cpp
    aac/AACSapiVoices.h
    aac/AACVoiceHelperLink.cpp
    aac/AACVoiceHelperLink.h
    voicehelper/AACVoiceHelperPipe.h)
endif()

# Vibration. Apple's is in Objective-C++.
if (IOS)
  enable_language (OBJCXX)
  list (APPEND AAC_SOURCES aac/haptics_ios.mm aac/backend/soundsession_ios.mm)
  # It asks UIKit about VoiceOver and Switch Control
  set_source_files_properties (aac/AACFramework.cpp PROPERTIES LANGUAGE OBJCXX)
elseif (APPLE)
  enable_language (OBJCXX)
  list (APPEND AAC_SOURCES aac/haptics_macos.mm)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list (APPEND AAC_SOURCES aac/haptics_linux.cpp)
endif()

if (MSVC OR APPLE)
  set (AAC_TARGET TeamTalk5)
else()
  set (AAC_TARGET teamtalk5)
endif()
qt_add_executable (${AAC_TARGET} WIN32 main.cpp resources.qrc aac/Symbols/Core/symbols.qrc aac/Symbols/Categories/topics.qrc ${AAC_SOURCES})

target_include_directories (${AAC_TARGET} PRIVATE
  .
  aac
  aac/backend
  aac/backend/Hardware
  aac/core
  aac/models
  aac/services
  aac/services/discovery
  aac/storage
  aac/ui
  aac/ui/connect
  aac/ui/session
  ${STANDARD_CLIENT_DIR}
  ${TEAMTALK_DLL_DIR})

if (TARGET TeamTalk5DLL)
  target_link_libraries (${AAC_TARGET} PRIVATE TeamTalk5DLL)
else()
  set (TEAMTALK5_NAME TeamTalk5)
  if (IOS)
    # The one that "make ios-arm64", "make ios-arm64-simulator" or "make ios-x64-simulator" in
    # Build puts together, with everything the library needs inside it
    if (CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator" AND CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
      set (TEAMTALK5_NAME TeamTalk5-x86_64-simulator)
    elseif (CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
      set (TEAMTALK5_NAME TeamTalk5-arm64-simulator)
    else()
      set (TEAMTALK5_NAME TeamTalk5-arm64)
    endif()
  endif()
  # It is not part of the iPad's system, which is the only place CMake would look
  find_library (TEAMTALK5_LIBRARY ${TEAMTALK5_NAME} PATHS ${TEAMTALK_DLL_DIR} NO_CMAKE_FIND_ROOT_PATH)
  if (NOT TEAMTALK5_LIBRARY)
    message (WARNING "Cannot find ${TEAMTALK5_NAME} in ${TEAMTALK_DLL_DIR}, so ${AAC_TARGET} will not link")
  else()
    target_link_libraries (${AAC_TARGET} PRIVATE ${TEAMTALK5_LIBRARY})
  endif()
endif()

target_link_libraries (${AAC_TARGET} PRIVATE
  Qt6::Widgets Qt6::Xml Qt6::Network Qt6::Multimedia
  Qt6::Sql Qt6::Bluetooth
  ZXing::ZXing)
if (AAC_USB_DEVICES)
  target_link_libraries (${AAC_TARGET} PRIVATE Qt6::SerialPort hidapi::hidapi)
else()
  target_compile_definitions (${AAC_TARGET} PRIVATE AAC_NO_USB_DEVICES)
endif()

if (WIN32)
  # Qt 6 headers don't work with the min and max macros in windows.h
  target_compile_definitions (${AAC_TARGET} PRIVATE NOMINMAX)
  # Game controllers. Before windowsapp, which would use the one for Store apps instead. Not
  # Xinput9_1_0, which says the same about every controller.
  target_link_libraries (${AAC_TARGET} PRIVATE xinput)
  # Gamepad haptics (Windows.Gaming.Input)
  target_link_libraries (${AAC_TARGET} PRIVATE windowsapp)
  # The older SAPI voices
  target_link_libraries (${AAC_TARGET} PRIVATE sapi)
elseif (APPLE)
  if (IOS)
    target_link_libraries (${AAC_TARGET} PRIVATE "-framework UIKit" "-framework CoreHaptics"
      "-framework AudioToolbox" "-framework AVFoundation") # for the TeamTalk library
    set (AAC_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/apple/Info-iOS.plist.in)
    target_sources (${AAC_TARGET} PRIVATE apple/Assets.xcassets)
    set_source_files_properties (apple/Assets.xcassets PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties (${AAC_TARGET} PROPERTIES
      XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
      XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET 18.0 # the oldest that Qt 6.12 works on
      XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2") # iPhone and iPad
  else()
    set (AAC_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/apple/Info.plist.in)
    target_link_libraries (${AAC_TARGET} PRIVATE "-framework AppKit")
  endif()
  # Apple ties this to the account of whoever publishes the app, so it has to be set to theirs
  set (AAC_APPLE_APP_ID com.example.teamtalk.aac CACHE STRING "What Apple knows the app by")
  set_target_properties (${AAC_TARGET} PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER ${AAC_APPLE_APP_ID}
    # Says why the app needs the camera, the microphone, Bluetooth and the network, and that it
    # opens TeamTalk links
    MACOSX_BUNDLE_INFO_PLIST ${AAC_INFO_PLIST}
    MACOSX_BUNDLE_BUNDLE_NAME TeamTalk
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
elseif (ANDROID)
  set_target_properties (${AAC_TARGET} PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android)
endif()
if (NOT WIN32)
  target_link_libraries (${AAC_TARGET} PRIVATE Qt6::TextToSpeech)
endif()

if (MSVC)
  target_compile_options (${AAC_TARGET} PRIVATE -DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS /utf-8)
endif()

# The app's words in other languages, see aac/core/AACTranslations.h. There are none yet.
# Drafts in translations/drafts are not built in. Move one up only when speakers have checked it.
# AAC_EXTRA_TRANSLATIONS is for trying more, such as the ones that translations/pretend.py makes.
file (GLOB AAC_TRANSLATIONS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/translations/aac_*.ts)
set (AAC_EXTRA_TRANSLATIONS "" CACHE STRING "More .ts files to build into the app")
list (APPEND AAC_TRANSLATIONS ${AAC_EXTRA_TRANSLATIONS})
if (AAC_TRANSLATIONS)
  find_package (Qt6 REQUIRED COMPONENTS LinguistTools)
  qt_add_translations (${AAC_TARGET} TS_FILES ${AAC_TRANSLATIONS} RESOURCE_PREFIX "/translations")
endif()

install (TARGETS ${AAC_TARGET} DESTINATION Client/aacTeamTalk)

# The licences of what is built into the app have to go with it
add_custom_command (TARGET ${AAC_TARGET} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_CURRENT_SOURCE_DIR}/licenses $<TARGET_FILE_DIR:${AAC_TARGET}>/licenses
  VERBATIM)
install (DIRECTORY licenses DESTINATION Client/aacTeamTalk)

# AACVoiceHelper is a small 32-bit program for voices that only work in 32-bit programs. It is
# 32-bit also when the app is 64-bit, so it has a compiler call of its own. Without it the app
# works too, but without those voices.
if (MSVC)
  get_filename_component (AAC_VC_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  find_program (AAC_VCVARS32 vcvars32.bat NO_DEFAULT_PATH
    PATHS "${AAC_VC_DIR}/../../../../../../Auxiliary/Build")
  if (NOT AAC_VCVARS32)
    message (WARNING "Building without AACVoiceHelper, which needs the 32-bit (x86) C++ tools")
  else()
    set (AAC_HELPER_DIR ${CMAKE_CURRENT_BINARY_DIR}/voicehelper)
    set (AAC_HELPER ${AAC_HELPER_DIR}/AACVoiceHelper.exe)
    file (MAKE_DIRECTORY ${AAC_HELPER_DIR})
    configure_file (voicehelper/build.bat.in ${AAC_HELPER_DIR}/build.bat @ONLY)
    add_custom_command (OUTPUT ${AAC_HELPER}
      COMMAND cmd /c "${AAC_HELPER_DIR}/build.bat"
      DEPENDS
        ${AAC_HELPER_DIR}/build.bat
        ${CMAKE_CURRENT_SOURCE_DIR}/aac/AACSapiVoices.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/aac/AACSapiVoices.h
        ${CMAKE_CURRENT_SOURCE_DIR}/voicehelper/AACSapi4Voices.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/voicehelper/AACSapi4Voices.h
        ${CMAKE_CURRENT_SOURCE_DIR}/voicehelper/AACVoiceHelperPipe.h
        ${CMAKE_CURRENT_SOURCE_DIR}/voicehelper/main.cpp
      COMMENT "Building the 32-bit AACVoiceHelper"
      VERBATIM)
    add_custom_target (AACVoiceHelper ALL DEPENDS ${AAC_HELPER}
      # The app looks for it in its own folder
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${AAC_HELPER} $<TARGET_FILE_DIR:${AAC_TARGET}>
      VERBATIM)
    install (PROGRAMS ${AAC_HELPER} DESTINATION Client/aacTeamTalk)
  endif()
endif()
