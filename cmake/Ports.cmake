# The platforms other than Windows: which backends of src/platform they are
# made of, how they are compiled and linked, and what is built of them.
# SMB_PLATFORM is LINUX, PS3 or PS4.

set(SMB_PLATFORM_SOURCES
    src/platform/common/AudioMixer.cpp
    src/platform/common/Png.cpp
    src/platform/compat/Msvc.cpp
    src/platform/posix/PlatformFile_Posix.cpp
    src/platform/posix/PlatformThread_Posix.cpp
)

add_compile_definitions(SMB_PLATFORM_${SMB_PLATFORM})
# The game is written against Microsoft's C library.
add_compile_options(-include ${CMAKE_SOURCE_DIR}/src/platform/compat/Msvc.h)
include_directories(src)
# Microsoft's compiler has these rules; the game's code was only ever built
# with them: a char is signed, overflow wraps, pointers of different types
# may point to the same thing, and floats keep to the order they are written in.
add_compile_options(-fsigned-char -fwrapv -fno-strict-aliasing -ffp-contract=off)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(SMB_PLATFORM STREQUAL "LINUX")
    list(APPEND SMB_PLATFORM_SOURCES
        src/platform/gl/PlatformGraphics_GLES2.cpp
        src/platform/posix/PlatformHttp_Posix.cpp
        src/platform/posix/PlatformTime_Posix.cpp
        src/platform/posix/PlatformUser_Posix.cpp
        src/platform/sdl/AudioOutput_SDL.cpp
        src/platform/sdl/PlatformInput_SDL.cpp
        src/platform/sdl/PlatformWindow_SDL.cpp
    )
endif()

function(smb_port_finish target)
    target_link_libraries(${target} smbdata)
    if(SMB_PLATFORM STREQUAL "LINUX")
        # SDL 3: the system's, or its source (https://github.com/libsdl-org/SDL)
        # built along.
        set(SDL3_SOURCE_DIR "" CACHE PATH "SDL 3's source, if the system has no SDL 3")
        if(SDL3_SOURCE_DIR)
            set(SDL_SHARED OFF CACHE BOOL "" FORCE)
            set(SDL_STATIC ON CACHE BOOL "" FORCE)
            set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
            enable_language(C)
            add_subdirectory(${SDL3_SOURCE_DIR} ${CMAKE_BINARY_DIR}/sdl EXCLUDE_FROM_ALL)
            target_link_libraries(${target} SDL3::SDL3-static)
        else()
            find_package(SDL3 REQUIRED CONFIG)
            target_link_libraries(${target} SDL3::SDL3)
        endif()
        find_package(Threads REQUIRED)
        target_link_libraries(${target} GLESv2 Threads::Threads)
        set_target_properties(${target} PROPERTIES OUTPUT_NAME "SuperMeatBoy")
    endif()
endfunction()
