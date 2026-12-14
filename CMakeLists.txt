# Super Meat Boy (PC) source reconstruction.
#
# The original exe is 32-bit x86 (Visual Studio 2013, D3D9). Configure for
# Win32 so struct layouts and pointer sizes match the binary:
#   cmake -S . -B build -A Win32
#   cmake --build build --config Release
cmake_minimum_required(VERSION 3.20)
project(SMBSourcePort CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    add_compile_options(/W3 /utf-8)
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(WARNING "Configure with -A Win32: the reconstruction targets 32-bit x86 like the original exe.")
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

add_executable(smbcheck tools/smbcheck.cpp)
target_link_libraries(smbcheck smbdata)

# The reconstructed game. Run it from the game folder (it opens
# gamedata.dat, UserData/... relative to the working directory).
add_executable(SuperMeatBoy WIN32
    src/game/main.cpp
    src/game/SuperMeatBoy.cpp
    src/game/MeatBoyCharactor.cpp
    src/game/CutSceneManager.cpp
    src/engine/Animation.cpp
    src/engine/Audio.cpp
    src/engine/Camera.cpp
    src/engine/D3DGraphics.cpp
    src/engine/Engine.cpp
    src/engine/FilePackage.cpp
    src/engine/FontEmitter.cpp
    src/engine/Graphics.cpp
    src/engine/Keyboard.cpp
    src/engine/Loader.cpp
    src/engine/PropertiesFile.cpp
    src/engine/RenderLayer.cpp
    src/engine/ResourcePool.cpp
    src/engine/ShaderFragments.cpp
    src/engine/ShaderLibrary.cpp
    src/engine/Texture.cpp
    src/engine/TexturePackage.cpp
    src/engine/VertexBuffer.cpp
    src/engine/WaveFile.cpp
    src/engine/GameLocalizedText.cpp
    src/engine/Log.cpp
    src/engine/Registry.cpp
    src/engine/Window.cpp
    src/engine/Win32/File.cpp
)
target_include_directories(SuperMeatBoy PRIVATE src)
target_link_libraries(SuperMeatBoy winmm shell32 xaudio2 ole32)
# Output named so it can't be confused with the original exe.
set_target_properties(SuperMeatBoy PROPERTIES OUTPUT_NAME "SuperMeatBoy_recon")

# Checks the reconstructed locdb loader against tools/loccheck.py.
add_executable(loctest tools/loctest.cpp
    src/engine/GameLocalizedText.cpp src/engine/Log.cpp src/engine/Window.cpp
    src/engine/FilePackage.cpp src/engine/Win32/File.cpp)
target_include_directories(loctest PRIVATE src)
