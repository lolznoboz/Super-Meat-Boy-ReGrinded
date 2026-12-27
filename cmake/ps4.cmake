# CMake toolchain file for the PS4 with the OpenOrbis toolchain
# (https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) and clang:
#   cmake -S . -B build-ps4 -DCMAKE_TOOLCHAIN_FILE=cmake/ps4.cmake
# OO_PS4_TOOLCHAIN, in the environment, is where it is.
if(NOT DEFINED ENV{OO_PS4_TOOLCHAIN})
    message(FATAL_ERROR "Set OO_PS4_TOOLCHAIN to the folder of the OpenOrbis toolchain.")
endif()
set(OO "$ENV{OO_PS4_TOOLCHAIN}")
set(SMB_PLATFORM PS4)

set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-freebsd12-elf)
set(CMAKE_AR llvm-ar CACHE FILEPATH "")
set(CMAKE_RANLIB llvm-ranlib CACHE FILEPATH "")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_CXX_COMPILER_WORKS 1)

set(CMAKE_CXX_FLAGS_INIT
    "-fPIC -funwind-tables -fexceptions -fcxx-exceptions -isysroot ${OO} -isystem ${OO}/include/c++/v1 -isystem ${OO}/include")
set(CMAKE_CXX_LINK_EXECUTABLE
    "ld.lld -m elf_x86_64 -pie --script ${OO}/link.x --eh-frame-hdr -L${OO}/lib <OBJECTS> -o <TARGET> <LINK_LIBRARIES> ${OO}/lib/crt1.o")

set(CMAKE_FIND_ROOT_PATH ${OO})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
