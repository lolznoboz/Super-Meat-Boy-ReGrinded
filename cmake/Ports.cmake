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
# A level's tiles in a few draws instead of one for each.
add_compile_definitions(SMB_TILE_BATCHES)
# Pictures that lie out of sight are not sent.
add_compile_definitions(SMB_SKIP_UNSEEN)
# Each of a level's lights only draws where it can be seen.
add_compile_definitions(SMB_LIGHT_AREAS)
# A light's shadows take the memory they need, not the most a level could.
add_compile_definitions(SMB_SMALL_SHADOWS)
if(NOT SMB_PLATFORM STREQUAL "PS3")
    # What a level's solid tiles will cover is not drawn (OpenGL only).
    add_compile_definitions(SMB_HIDE_COVERED)
endif()
if(NOT SMB_PLATFORM STREQUAL "LINUX")
    # Shows what the Xbox 360 version does where the PC version differs.
    add_compile_definitions(SMB_CONSOLE)
endif()
if(SMB_PLATFORM STREQUAL "PS4")
    # The engine's frames keep to the screen's.
    add_compile_definitions(SMB_SCREEN_PACE)
    # A level that is too much for 2160p is drawn with fewer pixels.
    add_compile_definitions(SMB_FEWER_PIXELS)
endif()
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
        src/platform/common/Dxt.cpp
        src/platform/common/Lz.cpp
        src/platform/common/TexturePack.cpp
        src/platform/common/TexturePackKey.cpp
        src/platform/gl/PlatformGraphics_GLES2.cpp
        src/platform/posix/PlatformHttp_Posix.cpp
        src/platform/posix/PlatformTime_Posix.cpp
        src/platform/posix/PlatformUser_Posix.cpp
        src/platform/sdl/AudioOutput_SDL.cpp
        src/platform/sdl/PlatformInput_SDL.cpp
        src/platform/sdl/PlatformWindow_SDL.cpp
    )
elseif(SMB_PLATFORM STREQUAL "PS4")
    list(APPEND SMB_PLATFORM_SOURCES
        src/platform/common/Dxt.cpp
        src/platform/common/Lz.cpp
        src/platform/common/PlatformInput_NoKeyboard.cpp
        src/platform/common/TexturePack.cpp
        src/platform/common/TexturePackKey.cpp
        src/platform/gl/PlatformGraphics_GLES2.cpp
        src/platform/posix/PlatformHttp_Posix.cpp
        src/platform/ps4/AudioOutput_PS4.cpp
        src/platform/ps4/Console_PS4.cpp
        src/platform/ps4/GlContext_PS4.cpp
        src/platform/ps4/PlatformInput_PS4.cpp
        src/platform/ps4/PlatformWindow_PS4.cpp
        src/platform/ps4/WideText_PS4.cpp
    )
    # Piglet has some 170 MB for textures; the title screen alone has 300.
    add_compile_definitions(SMB_GL_COMPRESS)
    # It takes a tenth of a second for each shader.
    add_compile_definitions(SMB_GL_SHADER_LIST)
    # The 467 MB of archives don't fit in what a program gets for its heap.
    add_compile_definitions(SMB_ARCHIVES_ON_DISK)
elseif(SMB_PLATFORM STREQUAL "PS3")
    set(SMB_PS3_ID "SMBP00002" CACHE STRING "The PS3 package's title id")
    set(shaders ${CMAKE_BINARY_DIR}/shaders)
    add_custom_command(OUTPUT ${shaders}/Ps3Shaders.cpp
        COMMAND ${CMAKE_COMMAND} -DCGCOMP=${PS3DEV}/bin/cgcomp -DOUT=${shaders}
            -P ${CMAKE_SOURCE_DIR}/src/platform/ps3/shaders/Shaders.cmake
        DEPENDS src/platform/ps3/shaders/Shaders.cmake src/platform/ps3/shaders/Vertex.vcg
        COMMENT "Compiling the shaders")
    list(APPEND SMB_PLATFORM_SOURCES
        src/platform/common/Lz.cpp
        src/platform/posix/PlatformHttp_Posix.cpp
        src/platform/common/PlatformInput_NoKeyboard.cpp
        src/platform/ps3/AudioOutput_PS3.cpp
        src/platform/common/Dxt.cpp
        src/platform/ps3/Guards.cpp
        src/platform/ps3/PlatformGraphics_RSX.cpp
        src/platform/ps3/PlatformInput_PS3.cpp
        src/platform/ps3/PlatformWindow_PS3.cpp
        src/platform/common/TexturePack.cpp
        src/platform/common/TexturePackKey.cpp
        ${shaders}/Ps3Shaders.cpp
    )
    # All there is is 256 MB.
    add_compile_definitions(SMB_ARCHIVES_ON_DISK SMB_PS3_ID="${SMB_PS3_ID}")
endif()

# The game's own files (gamedata.dat, resources/ ...), to be put into a
# console's package. They are not part of this project.
set(SMB_GAME_DIR "" CACHE PATH "Folder of the PC version's files, for the package")

# What lets a program use Piglet, the PS4's OpenGL ES (from the piglet sample
# of OpenOrbis).
set(SMB_PS4_AUTHINFO "000000000000000000000000001C004000FF000000000080000000000000000000000000000000000000008000400040000000000000008000000000000000080040FFFF000000F000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000")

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
    elseif(SMB_PLATFORM STREQUAL "PS3")
        target_link_libraries(${target} -lrsx -lgcm_sys -lio -laudio -lsysutil -lnet -lsysmodule -lrt -llv2 -lm)
        set_target_properties(${target} PROPERTIES OUTPUT_NAME "SuperMeatBoy.elf")
        set(stripped ${CMAKE_BINARY_DIR}/SuperMeatBoy.stripped.elf)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${PS3DEV}/ppu/bin/ppu-strip $<TARGET_FILE:${target}> -o ${stripped}
            COMMAND ${PS3DEV}/bin/sprxlinker ${stripped}
            # For RPCS3 and ps3load; the package signs its own.
            COMMAND ${PS3DEV}/bin/fself ${stripped} ${CMAKE_BINARY_DIR}/SuperMeatBoy.self
            COMMENT "Making SuperMeatBoy.self")
        add_custom_target(package
            COMMAND ${CMAKE_COMMAND} -E env PS3DEV=${PS3DEV}
                sh ${CMAKE_SOURCE_DIR}/cmake/ps3_package.sh ${CMAKE_BINARY_DIR} "${SMB_GAME_DIR}" ${SMB_PS3_ID}
            DEPENDS ${target} USES_TERMINAL VERBATIM)
    elseif(SMB_PLATFORM STREQUAL "PS4")
        target_link_libraries(${target} -lc -lkernel -lc++ -lSceSysmodule -lSceSystemService -lSceUserService
            -lScePad -lSceAudioOut -lSceNet -lSceVideoOut)
        set_target_properties(${target} PROPERTIES OUTPUT_NAME "SuperMeatBoy.elf")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E env OO_PS4_TOOLCHAIN=${OO} ${OO}/bin/linux/create-fself
                -in=$<TARGET_FILE:${target}> -out=${CMAKE_BINARY_DIR}/SuperMeatBoy.oelf
                --eboot ${CMAKE_BINARY_DIR}/eboot.bin --paid 0x3800000000000035 --authinfo ${SMB_PS4_AUTHINFO}
            COMMENT "Making eboot.bin")
        add_custom_target(package
            COMMAND sh ${CMAKE_SOURCE_DIR}/cmake/ps4_package.sh ${CMAKE_BINARY_DIR} "${SMB_GAME_DIR}"
            DEPENDS ${target} USES_TERMINAL VERBATIM)
    endif()
endfunction()
