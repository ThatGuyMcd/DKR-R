# Switch-only adapters at the project boundary; never patch pinned dependencies here.
if(NOT DKR_SWITCH)
    return()
endif()

# Exceptions and RTTI must actually work: DKR-R throws and catches Error
# types, and the runtime relies on RTTI. Stock Switch homebrew CMake
# templates pass -fno-exceptions -fno-rtti, so assert the flags compile
# rather than trusting the toolchain file.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_QUIET TRUE)
check_cxx_source_compiles("
struct Boom { };
int main(void) {
    try { throw Boom(); } catch (const Boom &) { return 0; }
    return 1;
}" DKR_SWITCH_HAS_EXCEPTIONS)
check_cxx_source_compiles("
#include <typeinfo>
struct Poly { virtual ~Poly() { } };
int main(void) {
    Poly value;
    return typeid(value).name() != nullptr ? 0 : 1;
}" DKR_SWITCH_HAS_RTTI)
unset(CMAKE_REQUIRED_QUIET)
if(NOT DKR_SWITCH_HAS_EXCEPTIONS)
    message(FATAL_ERROR
        "The Switch toolchain must compile C++ exceptions (do not pass -fno-exceptions).")
endif()
if(NOT DKR_SWITCH_HAS_RTTI)
    message(FATAL_ERROR
        "The Switch toolchain must preserve C++ RTTI (do not pass -fno-rtti).")
endif()

# newlib hides its POSIX/GNU declarations under strict -std=c++20 unless
# _GNU_SOURCE is set; the pinned N64ModernRuntime vendor code (fmt, miniz)
# calls fileno(), fdopen() and putc_unlocked(). This changes declarations
# only, never the ABI.
add_compile_definitions(_GNU_SOURCE)

# Phase 1 gates: no isolated SDL3 input process (in-process SDL2 instead),
# no libdatachannel Quick Join transport, and no integrated rollback. The
# qualification executables are host-side tools and never ship in the .nro.
set(DKR_RUNTIME_BUILD_SDL3_INPUT_HOST OFF CACHE BOOL "Switch uses in-process SDL2 input" FORCE)
set(DKR_NETPLAY_WEBRTC OFF CACHE BOOL "No libdatachannel port for Switch in phase 1" FORCE)
set(DKR_EXPERIMENTAL_RACE_TEST OFF CACHE BOOL "Owned rollback backend stays out of the Switch phase 1 build" FORCE)
set(DKR_LEGACY_QUALIFICATION OFF CACHE BOOL "Qualification executables are host-only" FORCE)
set(DKR_REPLAY_QUALIFICATION OFF CACHE BOOL "Qualification executables are host-only" FORCE)
set(DKR_EXPERIMENTAL_RENDER_QUALIFICATION OFF CACHE BOOL "Qualification executables are host-only" FORCE)
set(DKR_ANDROID_RENDER_QUALIFICATION OFF CACHE BOOL "Android render qualification is host-side" FORCE)

# Switch find modules (SDL2, nxvk) and the host-side shader compiler
# selection, mirroring cmake/android/ for the Android port.
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/switch")
set(CMAKE_PROJECT_plume_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/switch/HostShaders.cmake")

# devkitPro's toolchain prefers config packages, and the switch SDL2 config
# package hard-codes /opt/devkitpro paths. Resolve the portlib through the
# project's module up front; patches/rt64 forces module mode for RT64 too.
find_package(SDL2 REQUIRED MODULE)

# RT64 embeds compiled shaders with file_to_c, a host-native build tool. A
# cross-compiled copy cannot run on the build host, so build the tiny tool once
# with the default host generator (no toolchain) and hand RT64 its path. Same
# gate Android and iOS use; see patches/rt64/0023-switch-host-file-to-c.patch.
if(DKR_RUNTIME_BUILD_RT64)
    set(DKR_HOST_FILE_TO_C "" CACHE FILEPATH "Native host RT64 file_to_c executable")
    if(NOT EXISTS "${DKR_HOST_FILE_TO_C}")
        set(_dkr_host_tools "${CMAKE_BINARY_DIR}/switch-host-tools")
        if(CMAKE_HOST_WIN32)
            set(_dkr_file_to_c "${_dkr_host_tools}/Release/file_to_c.exe")
        else()
            set(_dkr_file_to_c "${_dkr_host_tools}/file_to_c")
        endif()
        message(STATUS "Switch: building the host file_to_c tool in ${_dkr_host_tools}")
        execute_process(
            COMMAND "${CMAKE_COMMAND}"
                    -S "${CMAKE_CURRENT_LIST_DIR}/../../switch/host-tools"
                    -B "${_dkr_host_tools}"
                    -DDKR_FILE_TO_C_SOURCE=${DKRPORT_ROOT}/extern/rt64/src/tools/file_to_c/file_to_c.cpp
                    -DCMAKE_BUILD_TYPE=Release
            RESULT_VARIABLE _dkr_host_configure
            OUTPUT_VARIABLE _dkr_host_output
            ERROR_VARIABLE _dkr_host_output
        )
        if(NOT _dkr_host_configure EQUAL 0)
            message(FATAL_ERROR "The host file_to_c configure failed:\n${_dkr_host_output}")
        endif()
        execute_process(
            COMMAND "${CMAKE_COMMAND}" --build "${_dkr_host_tools}" --config Release
            RESULT_VARIABLE _dkr_host_build
            OUTPUT_VARIABLE _dkr_host_output
            ERROR_VARIABLE _dkr_host_output
        )
        if(NOT _dkr_host_build EQUAL 0 OR NOT EXISTS "${_dkr_file_to_c}")
            message(FATAL_ERROR "The host file_to_c build failed:\n${_dkr_host_output}")
        endif()
        set(DKR_HOST_FILE_TO_C "${_dkr_file_to_c}" CACHE FILEPATH
            "Native host RT64 file_to_c executable" FORCE)
    endif()
endif()
