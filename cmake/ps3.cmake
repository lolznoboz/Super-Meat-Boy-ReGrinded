# CMake toolchain file for the PS3 with PSL1GHT and ps3toolchain
# (https://github.com/ps3dev/PSL1GHT), and NVIDIA's cgc for the shaders:
#   cmake -S . -B build-ps3 -DCMAKE_TOOLCHAIN_FILE=cmake/ps3.cmake
# PS3DEV, in the environment, is where they are (PSL1GHT too, if elsewhere).
if(NOT DEFINED ENV{PS3DEV})
    message(FATAL_ERROR "Set PS3DEV to the folder of ps3toolchain.")
endif()
set(PS3DEV "$ENV{PS3DEV}")
if(DEFINED ENV{PSL1GHT})
    set(PSL1GHT "$ENV{PSL1GHT}")
else()
    set(PSL1GHT "${PS3DEV}")
endif()
set(SMB_PLATFORM PS3)

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR ppu)
set(CMAKE_CXX_COMPILER ${PS3DEV}/ppu/bin/ppu-g++)
set(CMAKE_AR ${PS3DEV}/ppu/bin/ppu-ar CACHE FILEPATH "")
set(CMAKE_RANLIB ${PS3DEV}/ppu/bin/ppu-ranlib CACHE FILEPATH "")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_CXX_COMPILER_WORKS 1)

set(CMAKE_CXX_FLAGS_INIT
    "-mcpu=cell -mhard-float -ffunction-sections -fdata-sections -D_GLIBCXX11_USE_C99_STDIO -isystem ${PSL1GHT}/ppu/include -isystem ${PSL1GHT}/ppu/include/simdmath")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-mhard-float -Wl,--gc-sections -L${PSL1GHT}/ppu/lib")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
