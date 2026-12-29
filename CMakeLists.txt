# Super Meat Boy (PC) source reconstruction.
#
# The original exe is 32-bit x86 (Visual Studio 2013, D3D9). Configure for
# Win32 so struct layouts and pointer sizes match the binary:
#   cmake -S . -B build -A Win32
#   cmake --build build --config Release
#
# Linux, PS3 and PS4: see docs/PORTING.md.
cmake_minimum_required(VERSION 3.20)
project(SMBSourcePort CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    add_compile_options(/W3 /utf-8)
endif()

# The platforms: Windows, or one of these. The consoles' toolchain files
# (cmake/) set theirs.
if(NOT WIN32 AND NOT SMB_PLATFORM)
    set(SMB_PLATFORM LINUX)
endif()

if(WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(WARNING "Configure with -A Win32: the reconstruction targets 32-bit x86 like the original exe.")
endif()

if(SMB_PLATFORM)
    include(cmake/Ports.cmake)
endif()

# Data-format layer (ported from the SMB_PS3 project, validated against the PC data).
add_library(smbdata STATIC
    src/core/Vfs.cpp
    src/core/DatArchive.cpp
    src/core/TextConfig.cpp
    src/formats/Level.cpp
    src/formats/TexturePackage.cpp
    src/formats/CharProps.cpp
    src/formats/AnimPackage.cpp
    src/formats/BMFont.cpp
    src/formats/LocDb.cpp
    src/formats/XmaWav.cpp
    src/formats/GameData.cpp
)
target_include_directories(smbdata PUBLIC src)

if(WIN32)
    add_executable(smbcheck tools/smbcheck.cpp)
    target_link_libraries(smbcheck smbdata)
endif()

# Makes textures.dat from the player's own game files.
if(WIN32 OR SMB_PLATFORM STREQUAL "LINUX")
    add_executable(ps3textures EXCLUDE_FROM_ALL tools/ps3textures.cpp src/platform/common/Lz.cpp src/platform/common/Png.cpp
        src/platform/common/Dxt.cpp src/platform/common/TexturePackKey.cpp)
    target_include_directories(ps3textures PRIVATE src)
    if(WIN32)
        # One file that runs anywhere, without Microsoft's runtime.
        set_target_properties(ps3textures PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_link_libraries(ps3textures advapi32)
    else()
        find_package(Threads REQUIRED)
        target_link_libraries(ps3textures Threads::Threads -static-libstdc++ -static-libgcc)
    endif()
endif()

# The reconstructed game. Run it from the game folder (it opens
# gamedata.dat, UserData/... relative to the working directory).
add_executable(SuperMeatBoy WIN32
    src/game/main.cpp
    src/game/SuperMeatBoy.cpp
    src/game/MeatBoyCharactor.cpp
    src/game/MeatBoyMovement.cpp
    src/game/SMBAnimal.cpp
    src/game/SMBBoss.cpp
    src/game/ForestBoss.cpp
    src/game/HospitalBoss.cpp
    src/game/RaptureBoss.cpp
    src/game/FinalBoss.cpp
    src/game/SMBCreditRoll.cpp
    src/game/FactoryBoss.cpp
    src/game/HellBoss.cpp
    src/game/SMBPaletteObstacles.cpp
    src/game/SMBMenuCharacters.cpp
    src/game/MeatHUD.cpp
    src/game/ReplayRecorder.cpp
    src/game/SMBMenu.cpp
    src/game/SMBMenuLevelSelect.cpp
    src/game/SMBMenuPause.cpp
    src/game/SMBMenuChapterEnd.cpp
    src/game/SMBPopupMenu.cpp
    src/game/SMBLeaderBoard.cpp
    src/game/Achievements.cpp
    src/game/SMBSelectionMenu.cpp
    src/game/SMBSettingsMenu.cpp
    src/game/SMBRaceMenu.cpp
    src/game/SMBReplayManager.cpp
    src/game/SMBChapter.cpp
    src/game/SMBChapterData.cpp
    src/game/RaceMode.cpp
    src/game/SMBEditor.cpp
    src/game/SMBEditorDraw.cpp
    src/game/SMBEditorTools.cpp
    src/game/SMBEditorForms.cpp
    src/game/SMBInstructions.cpp
    src/game/SMBPortal.cpp
    src/game/SMBPortalBrowser.cpp
    src/game/PortalRequests.cpp
    src/game/EditorButton.cpp
    src/engine/UITextField.cpp
    src/game/CutSceneManager.cpp
    src/game/BloodyTiles.cpp
    src/game/MeatChunks.cpp
    src/game/SMBGameCamera.cpp
    src/game/SMBGameLevel.cpp
    src/game/SMBPalette.cpp
    src/game/SMBUpsell.cpp
    src/game/PalettePreload.cpp
    src/game/Lighting2D.cpp
    src/game/SMBCharacters.cpp
    src/game/RibbonEmitter.cpp
    src/game/ConsoleCharacters.cpp
    src/game/SMBInternetChapterSel.cpp
    src/game/TehInternets.cpp
    src/engine/Animation.cpp
    src/engine/Audio.cpp
    src/engine/AudioEffects.cpp
    src/engine/XAudioWin.cpp
    src/platform/local/PlatformServices_Local.cpp
    src/engine/Camera.cpp
    src/engine/D3DGraphics.cpp
    src/engine/Engine.cpp
    src/engine/FilePackage.cpp
    src/engine/FontEmitter.cpp
    src/engine/Graphics.cpp
    src/engine/Keyboard.cpp
    src/engine/LevelBase.cpp
    src/engine/LevelEdit.cpp
    src/engine/Input.cpp
    src/engine/Joystick.cpp
    src/engine/KeyCombo.cpp
    src/engine/Mouse.cpp
    src/engine/PopupMessage.cpp
    src/engine/UILabel.cpp
    src/engine/Loader.cpp
    src/engine/PropertiesFile.cpp
    src/engine/RenderLayer.cpp
    src/engine/OverridePackages.cpp
    src/engine/ResourcePool.cpp
    src/engine/ShaderFragments.cpp
    src/engine/ShaderLibrary.cpp
    src/engine/Sprite.cpp
    src/engine/SceneObject2D.cpp
    src/engine/Bounds.cpp
    src/engine/Texture.cpp
    src/engine/TexturePackage.cpp
    src/engine/VertexBuffer.cpp
    src/engine/WaveFile.cpp
    src/engine/GameLocalizedText.cpp
    src/engine/Log.cpp
    src/engine/Registry.cpp
    src/engine/Window.cpp
    src/engine/Win32/File.cpp
    src/engine/Win32/UserProfile.cpp
    src/second/Devices.cpp
    src/second/RaceOverlay.cpp
)
if(WIN32)
    target_sources(SuperMeatBoy PRIVATE
        src/platform/win32/PlatformAudio_XAudio2.cpp
        src/platform/win32/PlatformUser_Win32.cpp
        src/platform/common/Lz.cpp
        src/platform/common/TexturePack.cpp
        src/platform/common/TexturePackKey.cpp
        src/platform/JoystickReport.cpp
        src/platform/SonyPadReport.cpp
        src/platform/win32/PlatformInput_Win32.cpp
        src/platform/win32/PlatformInput_XInput.cpp
        src/platform/win32/PlatformInput_Sony.cpp
        src/platform/win32/PlatformInput_DirectInput.cpp
        src/platform/win32/PlatformDisplay_Win32.cpp
        src/platform/win32/PlatformFile_Win32.cpp
        src/platform/win32/PlatformHttp_WinHttp.cpp
        src/platform/win32/PlatformGraphics_D3D9.cpp
        src/platform/win32/PlatformKeyboard_DirectInput.cpp
        src/platform/win32/PlatformThread_Win32.cpp
        src/platform/win32/PlatformTime_Win32.cpp
        src/platform/win32/PlatformWindow_Win32.cpp
    )
else()
    target_sources(SuperMeatBoy PRIVATE ${SMB_PLATFORM_SOURCES})
endif()
target_include_directories(SuperMeatBoy PRIVATE src)

# The icon of the exe and its window. It isn't in the repo: put your own at
# src/platform/win32/SMB.ico and configure again. Without one the game builds
# with Windows' default icon.
if(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/src/platform/win32/SMB.ico")
    target_sources(SuperMeatBoy PRIVATE src/platform/win32/Game.rc)
endif()

# The second player of the two-player race plays in a copy of the game of
# their own (see src/second/SecondGame.h): the same source files compiled
# once more, each inside `namespace Player2`.
get_target_property(SMB_ALL_SOURCES SuperMeatBoy SOURCES)
list(APPEND SMB_ALL_SOURCES src/second/SecondGame.cpp)
set(SECOND_ENGINE Animation Camera FontEmitter LevelBase LevelEdit PopupMessage
    RenderLayer SceneObject2D Sprite UILabel UITextField)
foreach(source IN LISTS SMB_ALL_SOURCES)
    get_filename_component(name ${source} NAME_WE)
    if((source MATCHES "^src/game/" AND NOT name STREQUAL "main") OR
       name STREQUAL "SecondGame" OR
       (source MATCHES "^src/engine/" AND name IN_LIST SECOND_ENGINE))
        string(REGEX REPLACE "^src/" "" SECOND_SOURCE ${source})
        set(second_file ${CMAKE_BINARY_DIR}/second/Second_${name}.cpp)
        configure_file(src/second/Source.cpp.in ${second_file} @ONLY)
        target_sources(SuperMeatBoy PRIVATE ${second_file})
    endif()
endforeach()

if(NOT WIN32)
    smb_port_finish(SuperMeatBoy)
    return()   # what follows is Windows only
endif()

target_link_libraries(SuperMeatBoy smbdata winmm shell32 ole32 dinput8 dxguid xinput9_1_0 hid winhttp)

# Audio: XAudio2 2.9 from Microsoft's XAudio2Redist NuGet package, which
# ships xaudio2_9redist.dll next to the exe and runs on Windows 7 SP1 and
# later. (The original used XAudio2 2.7 from the DirectX runtime.) Extract
# the package to ../ThirdParty/XAudio2Redist/<version>, or point
# XAUDIO2REDIST_DIR at it. Without it the build falls back to the
# XAudio2 2.9 in Windows 10 and later.
set(XAUDIO2REDIST_DIR "${CMAKE_SOURCE_DIR}/../ThirdParty/XAudio2Redist/1.2.13"
    CACHE PATH "Extracted Microsoft.XAudio2.Redist NuGet package")
set(XAUDIO2REDIST_NATIVE "${XAUDIO2REDIST_DIR}/build/native")
if(EXISTS "${XAUDIO2REDIST_NATIVE}/include/xaudio2redist.h")
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(XAUDIO2REDIST_ARCH x86)
    else()
        set(XAUDIO2REDIST_ARCH x64)
    endif()
    target_include_directories(SuperMeatBoy BEFORE PRIVATE "${XAUDIO2REDIST_NATIVE}/include")
    target_link_libraries(SuperMeatBoy
        "${XAUDIO2REDIST_NATIVE}/$<IF:$<CONFIG:Debug>,debug,release>/lib/${XAUDIO2REDIST_ARCH}/xaudio2_9redist.lib")
    add_custom_command(TARGET SuperMeatBoy POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${XAUDIO2REDIST_NATIVE}/$<IF:$<CONFIG:Debug>,debug,release>/bin/${XAUDIO2REDIST_ARCH}/xaudio2_9redist.dll"
            "$<TARGET_FILE_DIR:SuperMeatBoy>")
    # Windows 7 headers: keeps the code from using anything newer.
    target_compile_definitions(SuperMeatBoy PRIVATE _WIN32_WINNT=0x0601)
else()
    message(WARNING "XAudio2Redist not found at ${XAUDIO2REDIST_DIR}: linking the Windows 10+ XAudio2.")
    target_link_libraries(SuperMeatBoy xaudio2)
endif()
# Output named so it can't be confused with the original exe.
set_target_properties(SuperMeatBoy PROPERTIES OUTPUT_NAME "SuperMeatBoy_recon")

# Checks the reconstructed locdb loader against tools/loccheck.py.
add_executable(loctest tools/loctest.cpp
    src/engine/GameLocalizedText.cpp src/engine/Log.cpp src/engine/Window.cpp
    src/engine/FilePackage.cpp src/engine/OverridePackages.cpp src/engine/Win32/File.cpp
    src/platform/win32/PlatformFile_Win32.cpp src/platform/win32/PlatformThread_Win32.cpp
    src/platform/win32/PlatformWindow_Win32.cpp)
target_include_directories(loctest PRIVATE src)

# Checks the DualShock 4 and DualSense report decoder with made-up reports.
add_executable(padtest tools/padtest.cpp src/platform/JoystickReport.cpp src/platform/SonyPadReport.cpp)
target_include_directories(padtest PRIVATE src)

# Makes, lists and unpacks .dat archives (custom archives for the mods folder).
add_executable(datpack tools/datpack.cpp)
target_link_libraries(datpack smbdata)
