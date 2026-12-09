# CMake toolchain for cross-building Ninja for DOS with the ChickenParts LLVM
# dos32 runtime (i386-pc-msdos, DPMI). Use together with -DNINJA_DOS32=ON:
#
#   cmake -G Ninja -S . -B build-dos32 \
#     -DCMAKE_TOOLCHAIN_FILE=misc/dos32/i386-pc-msdos.cmake \
#     -DNINJA_DOS32=ON -DLLVM_ROOT=/path/to/llvm
#
# LLVM_ROOT is an install of ChickenParts LLVM whose Clang resource directory
# carries lib/dos32 (the dos32 libc, libc++ and loader).

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR i386)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# try_compile projects re-read this file without the cache, so the value is
# handed to them through the environment.
if(LLVM_ROOT)
  set(ENV{NINJA_DOS32_LLVM_ROOT} "${LLVM_ROOT}")
elseif(DEFINED ENV{NINJA_DOS32_LLVM_ROOT})
  set(LLVM_ROOT "$ENV{NINJA_DOS32_LLVM_ROOT}")
else()
  message(FATAL_ERROR "Set LLVM_ROOT to the ChickenParts LLVM install")
endif()

set(CMAKE_C_COMPILER "${LLVM_ROOT}/bin/clang")
set(CMAKE_CXX_COMPILER "${LLVM_ROOT}/bin/clang++")
set(CMAKE_C_COMPILER_TARGET i386-pc-msdos)
set(CMAKE_CXX_COMPILER_TARGET i386-pc-msdos)
set(CMAKE_ASM_COMPILER "${LLVM_ROOT}/bin/clang")
set(CMAKE_ASM_COMPILER_TARGET i386-pc-msdos)
set(CMAKE_AR "${LLVM_ROOT}/bin/llvm-ar")
set(CMAKE_RANLIB "${LLVM_ROOT}/bin/llvm-ranlib")

set(CMAKE_C_FLAGS_INIT "-march=i386")
set(CMAKE_CXX_FLAGS_INIT "-march=i386")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
