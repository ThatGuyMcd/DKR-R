cmake_minimum_required(VERSION 3.24)

project(DKRRuntimePreparation LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

set(DKR_RELEASE_VERSION "" CACHE STRING "Public DKR-R release version")
if(DKR_RELEASE_VERSION STREQUAL "")
    file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../VERSION" DKR_RELEASE_VERSION LIMIT_COUNT 1)
endif()
if(DKR_RELEASE_VERSION STREQUAL "")
    set(DKR_RELEASE_VERSION "development")
endif()
include(cmake/NetworkCompatibility.cmake)
dkr_read_network_compatibility("${CMAKE_CURRENT_LIST_DIR}/../NETWORK_COMPATIBILITY")

string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" DKR_RELEASE_VERSION_NUMERIC "${DKR_RELEASE_VERSION}")
if(DKR_RELEASE_VERSION_NUMERIC STREQUAL "")
    set(DKR_RELEASE_VERSION_NUMERIC "1.0.4")
endif()
string(REGEX MATCH "-rc([0-9]+)$" DKR_RELEASE_RC_MATCH "${DKR_RELEASE_VERSION}")
if(DKR_RELEASE_RC_MATCH)
    set(DKR_RELEASE_BUILD_NUMBER "${CMAKE_MATCH_1}")
else()
    set(DKR_RELEASE_BUILD_NUMBER "1")
endif()

# Package the configured version, not a label supplied for an unrelated binary.
file(
    WRITE "${CMAKE_BINARY_DIR}/dkr-release.json"
    "{\"version\":\"${DKR_RELEASE_VERSION}\",\"build_number\":${DKR_RELEASE_BUILD_NUMBER}}\n"
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Older Apple libc++ (Xcode 16) ships std::jthread and std::stop_token only
# behind -fexperimental-library; newer toolchains provide them by default.
if(APPLE)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-std=c++20")
    check_cxx_source_compiles(
        "#include <thread>
int main() { std::jthread t([](std::stop_token) {}); }"
        DKR_HAS_JTHREAD
    )
    if(NOT DKR_HAS_JTHREAD)
        add_compile_options($<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-fexperimental-library>)
        add_link_options(-fexperimental-library)
    endif()
    unset(CMAKE_REQUIRED_FLAGS)
endif()
set(CMAKE_CXX_EXTENSIONS OFF)

if(IOS)
    set(BUILD_TESTING OFF CACHE BOOL "No test harness in the sideload app" FORCE)
endif()
include(CTest)
include(cmake/ProjectTests.cmake)
include(cmake/SourceRoots.cmake)
include(cmake/SimulationFlags.cmake)
include(cmake/GuestSymbols.cmake)
dkr_guest_symbols_everywhere()
include(cmake/Localisation.cmake)
dkr_add_localisation()

if(BUILD_TESTING AND NOT ANDROID)
    add_executable(DKRLauncherCopyTests tests/launcher_copy_tests.cpp)
    target_include_directories(DKRLauncherCopyTests PRIVATE src/game)
    add_test(NAME DKRLauncherCopy COMMAND DKRLauncherCopyTests)
endif()

option(DKR_RUNTIME_BUILD_GENERATED "Compile N64Recomp-generated DKR CPU functions" ON)
option(DKR_RUNTIME_BUILD_RT64 "Also configure and compile the pinned RT64 renderer" OFF)
include(cmake/HostSanitizers.cmake)
include(cmake/RegressionHarness.cmake)
option(DKR_LEGACY_QUALIFICATION "Build private real-runtime legacy scene qualification hooks (not for packaging)" OFF)
option(DKR_REPLAY_QUALIFICATION "Private real-game replay fixtures; never package" OFF)
option(DKR_EXPERIMENTAL_RENDER_QUALIFICATION "PRIVATE generation-retirement GPU probe; never package" OFF)
option(DKR_EXPERIMENTAL_RACE_TEST "Owned rollback backend in the existing launcher (64-bit targets)" OFF)
if(DKR_EXPERIMENTAL_RACE_TEST AND (IOS OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8))
    message(FATAL_ERROR "Integrated rollback requires a 64-bit desktop or Android target.")
endif()
set(DKR_PATCH_POLICY_V77 "${CMAKE_CURRENT_LIST_DIR}/dkr.us.v77.recomp-policy.json")
set(DKR_PATCH_POLICY_V80 "${CMAKE_CURRENT_LIST_DIR}/dkr.us.v80.recomp-policy.json")
foreach(DKR_PATCH_POLICY_FILE IN ITEMS "${DKR_PATCH_POLICY_V77}" "${DKR_PATCH_POLICY_V80}")
    if(NOT EXISTS "${DKR_PATCH_POLICY_FILE}")
        message(FATAL_ERROR "Missing Patch Pipeline policy: ${DKR_PATCH_POLICY_FILE}")
    endif()
endforeach()
file(SHA256 "${DKR_PATCH_POLICY_V77}" DKR_PATCH_POLICY_V77_SHA256)
file(SHA256 "${DKR_PATCH_POLICY_V80}" DKR_PATCH_POLICY_V80_SHA256)
set(DKR_PATCH_POLICY_SHA256 "v77:${DKR_PATCH_POLICY_V77_SHA256}|v80:${DKR_PATCH_POLICY_V80_SHA256}")
set(DKR_TEST_ROM_V77 "" CACHE FILEPATH "Optional local US v1.0 ROM for revision tests")
set(DKR_TEST_ROM_V80_Z64 "" CACHE FILEPATH "Optional local US Rev A z64 ROM for revision tests")
set(DKR_TEST_ROM_V80_SWAPPED "" CACHE FILEPATH "Optional local US Rev A byte-swapped ROM for revision tests")
set(DKR_MODERN_RUNTIME_SOURCE "${DKR_DEPENDENCIES_DIR}/n64-modern-runtime")
set(DKR_RECOMP_SOURCE "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp")
set(DKR_RT64_SOURCE "${DKR_DEPENDENCIES_DIR}/rt64")
if(WIN32)
    # RT64 links SDL2 and SDL2main by name and adds their import-library folder
    # only inside its own directory, so every target here that links rt64
    # (directly or through a static library such as DKRLegacyModCore) needs it.
    link_directories("${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64")
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_executable(DKRLavaGlowTests tests/lava_glow_tests.cpp)
    target_include_directories(DKRLavaGlowTests PRIVATE src/game)
    add_test(NAME DKRLavaGlow COMMAND DKRLavaGlowTests)
    add_executable(DKREnhancedWaterPolicyTests tests/enhanced_water_policy_tests.cpp)
    target_include_directories(DKREnhancedWaterPolicyTests PRIVATE src/game "${DKR_RT64_SOURCE}/src/contrib" src/water)
    add_test(NAME DKREnhancedWaterPolicy COMMAND DKREnhancedWaterPolicyTests)
endif()

set(DKR_GEKKONET_SOURCE "${DKR_DEPENDENCIES_DIR}/gekkonet")
set(DKR_MONOCYPHER_SOURCE "${DKR_DEPENDENCIES_DIR}/monocypher")
set(DKR_LIBDATACHANNEL_SOURCE "${DKR_DEPENDENCIES_DIR}/libdatachannel")
set(DKR_MBEDTLS_SOURCE "${DKR_DEPENDENCIES_DIR}/mbedtls")
set(DKR_SDL3_SOURCE "${DKR_DEPENDENCIES_DIR}/sdl3")
if(ANDROID)
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/AndroidPlatform.cmake")
endif()
if(IOS)
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/iOSPlatform.cmake")
endif()
option(DKR_RUNTIME_BUILD_SDL3_INPUT_HOST "Build the isolated SDL3 native controller and sensor host" ON)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/PreparedInputs.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/BuildInputs.cmake")
set(DKR_GENERATED_SOURCE_V77
    "${CMAKE_CURRENT_LIST_DIR}/RecompiledFuncs"
    CACHE PATH
    "N64Recomp-generated CPU source for DKR US v1.0"
)
set(DKR_GENERATED_SOURCE_V80 "" CACHE PATH "N64Recomp-generated CPU source for DKR US Rev A/v1.1")
set(DKR_GENERATED_RSP_SOURCE
    "${CMAKE_CURRENT_LIST_DIR}/RecompiledRSP"
    CACHE PATH
    "RSPRecomp-generated source for the selected DKR revision"
)
set(DKR_GENERATED_FILE_COUNT 0)

option(DKR_NETPLAY_WEBRTC "Build the optional five-character Quick Join transport" ON)
include(cmake/DependencyPreflight.cmake)

if(DKR_RUNTIME_BUILD_GENERATED)
    if(DKR_GENERATED_SOURCE_V80 STREQUAL "")
        message(
            FATAL_ERROR
            "DKR_GENERATED_SOURCE_V80 must name the generated US Rev A/v1.1 "
            "CPU source directory. Both revision payloads are linked into the "
            "same DKR-R executable."
        )
    endif()
    get_filename_component(DKR_GENERATED_SOURCE_V77_ABSOLUTE "${DKR_GENERATED_SOURCE_V77}" ABSOLUTE)
    get_filename_component(DKR_GENERATED_SOURCE_V80_ABSOLUTE "${DKR_GENERATED_SOURCE_V80}" ABSOLUTE)
    if(DKR_GENERATED_SOURCE_V77_ABSOLUTE STREQUAL DKR_GENERATED_SOURCE_V80_ABSOLUTE)
        message(
            FATAL_ERROR
            "The v1.0 and Rev A CPU payloads must come from different generated "
            "source directories; protected generated output is never rewritten."
        )
    endif()
endif()

if(NOT EXISTS "${DKR_MODERN_RUNTIME_SOURCE}/CMakeLists.txt")
    message(
        FATAL_ERROR
        "N64ModernRuntime has not been prepared at ${DKR_MODERN_RUNTIME_SOURCE}. "
        "Run Build-DKR-Runtime.cmd first."
    )
endif()
if(NOT EXISTS "${DKR_RECOMP_SOURCE}/include/recomp.h")
    message(
        FATAL_ERROR
        "The N64Recomp submodule pinned by N64ModernRuntime is missing at ${DKR_RECOMP_SOURCE}. "
        "Run Build-DKR-Runtime.cmd first."
    )
endif()

# N64ModernRuntime exports the ultramodern and librecomp targets used by
# production recompilation projects. It carries GPL-3.0 licensing; see the
# runtime preparation notice before distributing a linked executable.
add_subdirectory("${DKR_MODERN_RUNTIME_SOURCE}" "${CMAKE_BINARY_DIR}/n64-modern-runtime")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/PerformancePatches.cmake")
# Lobby stability's owned adapter for osSpTaskStartGo: task_submission.cpp
# includes librecomp's unchanged sp.cpp (named in sdk_task_source.hpp), so
# librecomp compiles the wrapper in its place.
set_source_files_properties(
    "${DKR_MODERN_RUNTIME_SOURCE}/librecomp/src/sp.cpp"
    TARGET_DIRECTORY librecomp
    PROPERTIES HEADER_FILE_ONLY ON
)
target_sources(librecomp PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game/task_submission.cpp")
if(MSVC)
    # The C entrypoint forwards C++ failures through a scoped permission; /EHc
    # would let MSVC skip that unwind.
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/src/game/task_submission.cpp"
        TARGET_DIRECTORY librecomp
        PROPERTIES COMPILE_OPTIONS "/EHs;/EHc-"
    )
endif()
if(MSVC)
    # The pinned dependencies enable multi-processor compilation internally.
    # Serialize writes to each target PDB from the project boundary so clean
    # release builds remain reliable without modifying either submodule.
    foreach(DKR_PDB_SAFE_TARGET IN ITEMS N64Recomp ultramodern librecomp)
        if(TARGET ${DKR_PDB_SAFE_TARGET})
            target_compile_options(${DKR_PDB_SAFE_TARGET} PRIVATE /FS)
        endif()
    endforeach()
    if(TARGET miniz)
        # Upstream adds /Zi even in Release. Embed its debug information in
        # each object: Ninja's parallel sources must not share miniz.pdb.
        target_compile_options(miniz PRIVATE /Z7)
        # sccache still interprets upstream's literal /Zi as a PDB output even
        # after /Z7 overrides it. Compile these few sources directly.
        set_property(TARGET miniz PROPERTY C_COMPILER_LAUNCHER "")
    endif()
endif()
if(TARGET miniz AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_C_COMPILER_ID MATCHES "Clang")
    # miniz takes its 64-bit file functions from _GNU_SOURCE, which upstream
    # defines for GCC only. Under Clang with CMAKE_C_EXTENSIONS off, glibc then
    # declares neither ftello64 nor ftello and miniz_zip.c does not compile.
    target_compile_definitions(miniz PRIVATE _GNU_SOURCE)
endif()

if(NOT EXISTS "${DKR_GEKKONET_SOURCE}/GekkoLib/CMakeLists.txt")
    message(FATAL_ERROR "GekkoNet has not been prepared at ${DKR_GEKKONET_SOURCE}. " "Run Build-DKR-Runtime.cmd first.")
endif()
set(NO_ASIO_BUILD ON CACHE BOOL "DKR-R supplies its own authenticated transport" FORCE)
set(BUILD_DOCS OFF CACHE BOOL "Do not build dependency documentation" FORCE)
add_subdirectory("${DKR_GEKKONET_SOURCE}" "${CMAKE_BINARY_DIR}/gekkonet")
if(MSVC)
    # DKR-R and N64ModernRuntime use the DLL CRT. GekkoNet's upstream static
    # target defaults to /MT, which is unsafe once rollback pulls its objects
    # into the final executable. Align the target at the project boundary;
    # never modify the pinned dependency itself.
    set_property(TARGET GekkoNet PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()
set(CMAKE_CXX_STANDARD 20)

if(NOT EXISTS "${DKR_MONOCYPHER_SOURCE}/src/monocypher.c")
    message(
        FATAL_ERROR
        "Monocypher has not been prepared at ${DKR_MONOCYPHER_SOURCE}. "
        "Run Build-DKR-Runtime.cmd first."
    )
endif()
add_library(DKRNetplayCrypto STATIC "${DKR_MONOCYPHER_SOURCE}/src/monocypher.c")

if(DKR_NETPLAY_WEBRTC)
    if(NOT EXISTS "${DKR_LIBDATACHANNEL_SOURCE}/CMakeLists.txt")
        message(
            FATAL_ERROR
            "libdatachannel has not been prepared at ${DKR_LIBDATACHANNEL_SOURCE}. "
            "Run the pinned dependency preparation step first, or configure "
            "DKR_NETPLAY_WEBRTC=OFF for a UDP-only developer build."
        )
    endif()
    if(NOT EXISTS "${DKR_MBEDTLS_SOURCE}/CMakeLists.txt")
        message(
            FATAL_ERROR
            "Mbed TLS has not been prepared at ${DKR_MBEDTLS_SOURCE}. "
            "Run the pinned dependency preparation step first."
        )
    endif()
    set(DKR_SAVED_SKIP_INSTALL_RULES "${CMAKE_SKIP_INSTALL_RULES}")
    set(CMAKE_SKIP_INSTALL_RULES ON)
    set(ENABLE_PROGRAMS OFF CACHE BOOL "Do not build Mbed TLS programs" FORCE)
    set(ENABLE_TESTING OFF CACHE BOOL "Do not build Mbed TLS tests" FORCE)
    set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "Dependency warnings are not fatal" FORCE)
    set(MBEDTLS_USER_CONFIG_FILE
        "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay/mbedtls_dkrr_user_config.h"
        CACHE FILEPATH
        "DKR-R Mbed TLS protocol extensions"
        FORCE
    )
    # mbedtls_dkrr_user_config.h enables MBEDTLS_THREADING_C: libdatachannel runs
    # TLS and DTLS handshakes (all of which call psa_crypto_init) on several
    # threads. Everywhere but Windows that is the pthread backend, which needs
    # the library linked with pthread explicitly on older glibc.
    set(LINK_WITH_PTHREAD ON CACHE BOOL "Link Mbed TLS with pthread (MBEDTLS_THREADING_PTHREAD)" FORCE)
    add_subdirectory("${DKR_MBEDTLS_SOURCE}" "${CMAKE_BINARY_DIR}/mbedtls" EXCLUDE_FROM_ALL)
    if(WIN32)
        # MBEDTLS_THREADING_ALT includes "threading_alt.h" from mbedtls/threading.h:
        # every consumer of the Mbed TLS headers needs the SRWLOCK mutex definition.
        foreach(_dkr_mbedtls_target mbedcrypto mbedx509 mbedtls)
            target_include_directories(
                ${_dkr_mbedtls_target}
                PUBLIC "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay/mbedtls_threading"
            )
        endforeach()
    endif()
    if(NOT TARGET MbedTLS::MbedTLS)
        add_library(MbedTLS::MbedTLS ALIAS mbedtls)
    endif()
    if(NOT TARGET MbedTLS::MbedCrypto)
        add_library(MbedTLS::MbedCrypto ALIAS mbedcrypto)
    endif()
    if(NOT TARGET MbedTLS::MbedX509)
        add_library(MbedTLS::MbedX509 ALIAS mbedx509)
    endif()
    set(NO_MEDIA ON CACHE BOOL "DKR-R uses WebRTC data channels only" FORCE)
    set(NO_EXAMPLES ON CACHE BOOL "Do not build libdatachannel examples" FORCE)
    set(NO_TESTS ON CACHE BOOL "Do not build libdatachannel dependency tests" FORCE)
    set(USE_NICE OFF CACHE BOOL "Use libjuice ICE backend" FORCE)
    set(USE_MBEDTLS ON CACHE BOOL "Use the pinned static Mbed TLS provider" FORCE)
    add_subdirectory("${DKR_LIBDATACHANNEL_SOURCE}" "${CMAKE_BINARY_DIR}/libdatachannel")
    if(UNIX AND TARGET juice)
        # libjuice compiles its POSIX implementation as strict C11. glibc
        # consequently hides the standard recursive-mutex and getnameinfo
        # declarations unless a feature profile is selected. Apply that
        # requirement at our dependency boundary so the pinned source remains
        # untouched and Windows/macOS builds are unaffected.
        target_compile_definitions(juice PRIVATE _DEFAULT_SOURCE)
    endif()
    set(CMAKE_SKIP_INSTALL_RULES "${DKR_SAVED_SKIP_INSTALL_RULES}")
    unset(DKR_SAVED_SKIP_INSTALL_RULES)
endif()
target_include_directories(DKRNetplayCrypto PUBLIC "${DKR_MONOCYPHER_SOURCE}/src")

include(cmake/Updates.cmake)

add_library(
    DKRNetplayCore
    STATIC
    src/game/netplay/authoritative_state.cpp
    src/game/netplay/authoritative_state_codec.cpp
    src/game/netplay/check_autopilot.cpp
    src/game/determinism_state_hash.cpp
    src/game/netplay/datagram_socket.cpp
    src/game/netplay/direct_session.cpp
    src/game/netplay/online_mod_admission.cpp
    src/game/netplay/failure_recorder.cpp
    src/game/netplay/friend_service.cpp
    src/game/netplay/gekko_direct_adapter.cpp
    src/game/netplay/lan_discovery.cpp
    src/game/netplay/netplay_lobby.cpp
    src/game/netplay/netplay_manifest_builder.cpp
    src/game/netplay/online_input_broker.cpp
    src/game/netplay/netplay_protocol.cpp
    src/game/netplay/netplay_timeline.cpp
    src/game/netplay/netplay_types.cpp
    src/game/netplay/network_interfaces.cpp
    src/game/netplay/port_mapping.cpp
    src/game/netplay/replay_recorder.cpp
    src/game/netplay/quick_join_transport.cpp
    src/game/netplay/rollback_ring.cpp
    src/game/netplay/rollback_simulation_state.cpp
    src/game/netplay/rollback_state_store.cpp
    src/game/netplay/experimental_rollback.cpp
    src/game/netplay/experimental_checkpoint_hash.cpp
    src/game/netplay/experimental_owner_inputs.cpp
    src/game/netplay/experimental_timeline.cpp
    src/game/netplay/experimental_epoch.cpp
    src/game/netplay/experimental_session.cpp
    src/game/netplay/experimental_network.cpp
    src/game/netplay/experimental_launch.cpp
    src/game/netplay/experimental_lobby_admission.cpp
    src/game/netplay/experimental_pump.cpp
    src/game/netplay/experimental_eeprom.cpp
    src/game/netplay/experimental_presentation.cpp
    src/game/netplay/local_scenery.cpp
    src/game/netplay/experimental_present_gate.cpp
    src/game/netplay/replay_qualification.cpp
    src/game/netplay/runtime_state.cpp
    src/game/netplay/secure_channel.cpp
    src/game/netplay/session_transport.cpp
    src/game/netplay/windows_firewall.cpp
    # Spectator parties, lobby restoration, rollback connection checks and the
    # online directory.
    src/game/party.cpp
    src/game/confirmed_feed.cpp
    src/game/party_codec.cpp
    src/game/checkpoint_transfer.cpp
    src/game/observer_playback.cpp
    src/game/confirmed_observer.cpp
    src/game/owner_export.cpp
    src/game/party_link.cpp
    src/game/owned_observer.cpp
    src/game/lobby_adapter.cpp
    src/game/rollback_check.cpp
    src/game/online_directory.cpp
)
target_include_directories(
    DKRNetplayCore
    PUBLIC
        "${CMAKE_CURRENT_LIST_DIR}/src/game"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay"
        "${DKR_RECOMP_SOURCE}/include"
)
target_include_directories(DKRNetplayCore PRIVATE "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty")
target_link_libraries(DKRNetplayCore PUBLIC GekkoNet DKRNetplayCrypto)
# The directory owner and the mod sync report through the stability control
# bridge, so the netplay core carries it. The second call further down adds
# the checks whose production targets don't exist yet at this point.
include(cmake/OnlineStability.cmake)
dkr_add_online_stability()
target_link_libraries(DKRNetplayCore PUBLIC DKROnlineStabilityCore)
if(BUILD_TESTING)
    include(cmake/AnalogueDriving.cmake)
    dkr_add_analogue_driving_checks()
    include(cmake/LauncherThemes.cmake)
    dkr_add_launcher_theme_checks()
    include(cmake/LibraryUi.cmake)
    dkr_add_library_ui_checks()
    include(cmake/VehicleLighting.cmake)
    dkr_add_vehicle_lighting_checks()
    include(cmake/ControllerFeedback.cmake)
    dkr_add_controller_feedback_checks()
endif()
if(DKR_NETPLAY_WEBRTC)
    target_link_libraries(DKRNetplayCore PUBLIC datachannel)
    target_include_directories(DKRNetplayCore PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include")
    target_compile_definitions(DKRNetplayCore PUBLIC DKR_NETPLAY_WEBRTC=1)
else()
    target_compile_definitions(DKRNetplayCore PUBLIC DKR_NETPLAY_WEBRTC=0)
endif()
if(WIN32)
    target_link_libraries(
        DKRNetplayCore
        PUBLIC ws2_32 bcrypt iphlpapi ole32 oleaut32 shell32
    )
    target_link_libraries(DKRNetplayCore PRIVATE Crypt32)
endif()

if(DKR_RUNTIME_BUILD_RT64 AND DKR_RUNTIME_BUILD_SDL3_INPUT_HOST)
    if(NOT EXISTS "${DKR_SDL3_SOURCE}/CMakeLists.txt")
        message(
            FATAL_ERROR
            "SDL3 input support requires the pinned extern/sdl3 checkout. "
            "Run the dependency preparation."
        )
    endif()
    set(SDL_SHARED ON CACHE BOOL "Build the SDL3 runtime library" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "Do not build a duplicate static SDL3" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "Disable SDL3 test support" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "Disable SDL3 tests" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "Disable SDL3 examples" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "Do not install embedded SDL3" FORCE)
    set(SDL_UNINSTALL OFF CACHE BOOL "Do not create SDL3 uninstall target" FORCE)
    add_subdirectory("${DKR_SDL3_SOURCE}" "${CMAKE_BINARY_DIR}/sdl3" EXCLUDE_FROM_ALL)
endif()

if(DKR_RUNTIME_BUILD_RT64 AND DKR_RUNTIME_BUILD_SDL3_INPUT_HOST)
    add_executable(DKRSdl3InputHost src/game/controller_feedback/input_host.cpp)
    target_include_directories(DKRSdl3InputHost PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_compile_definitions(DKRSdl3InputHost PRIVATE NOMINMAX)
    target_link_libraries(DKRSdl3InputHost PRIVATE SDL3::SDL3-shared)
    set_target_properties(
        DKRSdl3InputHost
        PROPERTIES
            OUTPUT_NAME "DKR-R-InputHost"
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/libexec/dkr-r"
            BUILD_RPATH "$ORIGIN"
            INSTALL_RPATH "$ORIGIN"
    )
    foreach(config Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${config}" config_upper)
        set_target_properties(
            DKRSdl3InputHost
            PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}/libexec/dkr-r"
        )
    endforeach()
    if(WIN32)
        target_link_libraries(DKRSdl3InputHost PRIVATE ws2_32)
        add_custom_command(
            TARGET DKRSdl3InputHost
            POST_BUILD
            COMMAND
                "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:SDL3-shared>"
                "$<TARGET_FILE_DIR:DKRSdl3InputHost>/SDL3.dll"
            VERBATIM
        )
    else()
        add_custom_command(
            TARGET DKRSdl3InputHost
            POST_BUILD
            COMMAND
                "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_SONAME_FILE:SDL3-shared>"
                "$<TARGET_FILE_DIR:DKRSdl3InputHost>/$<TARGET_SONAME_FILE_NAME:SDL3-shared>"
            VERBATIM
        )
    endif()
endif()

option(
    DKR_ANDROID_RENDER_QUALIFICATION
    "Private desktop qualification of Android render-pass stages; never package"
    OFF
)
if(DKR_RUNTIME_BUILD_RT64)
    if(NOT EXISTS "${DKR_RT64_SOURCE}/CMakeLists.txt")
        message(FATAL_ERROR "RT64 has not been prepared at ${DKR_RT64_SOURCE}. " "Run Prepare-DKR-Runtime.cmd first.")
    endif()
    set(RT64_STATIC TRUE CACHE BOOL "Build RT64 as a static runtime dependency" FORCE)
    if(ANDROID)
        set(RT64_SDL_WINDOW_VULKAN FALSE CACHE BOOL "Android uses ANativeWindow" FORCE)
    else()
        set(RT64_SDL_WINDOW_VULKAN TRUE CACHE BOOL "Allow SDL/Vulkan window integration" FORCE)
    endif()
    add_compile_definitions(HLSL_CPU)
    add_subdirectory("${DKR_RT64_SOURCE}" "${CMAKE_BINARY_DIR}/rt64")
    # Layer selection is a checked build-stage patch; never edit RT64 itself.
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        texture-layer-priority
        "${DKRPORT_ROOT}/patches/rt64/texture-layer-priority.patch"
        src/hle/rt64_rdp_tmem.cpp
    )
    if(ANDROID)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set_property(
            TARGET file_to_c
            PROPERTY
                CROSSCOMPILING_EMULATOR
                    "${Python3_EXECUTABLE};${DKRPORT_ROOT}/scripts/run_host_shader_tool.py;${DKR_HOST_FILE_TO_C}"
        )
        target_sources(nfd PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/android/android_file_dialog.cpp")
        target_link_libraries(nfd PRIVATE SDL2::SDL2)
        get_target_property(DKR_RT64_SOURCES rt64 SOURCES)
        list(FILTER DKR_RT64_SOURCES EXCLUDE REGEX "(^|/)rt64_application_window\\.cpp$")
        set_property(TARGET rt64 PROPERTY SOURCES "${DKR_RT64_SOURCES}")
        target_sources(rt64 PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/android/android_rt64_window.cpp")
        target_link_libraries(rt64 SDL2::SDL2 android log)
        include("${CMAKE_CURRENT_LIST_DIR}/cmake/android/RendererPatches.cmake")
    endif()
    # Android's RGBA patch and the resource budget compose on the same staged
    # application source. Desktop starts from the unchanged dependency source.
    if(ANDROID)
        set(DKR_RESOURCE_PATCH_SOURCE "${CMAKE_BINARY_DIR}/generated/android-renderer")
        dkr_stage_patch(
            plume
            "${DKR_RT64_SOURCE}"
            android-vulkan-surface
            "${DKRPORT_ROOT}/patches/android/vulkan-surface-capabilities.patch"
            src/contrib/plume/plume_vulkan.cpp
            src/contrib/plume/plume_vulkan.h
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-vulkan-surface"
            android-vulkan-descriptors
            "${DKRPORT_ROOT}/patches/android/vulkan-descriptor-safety.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        dkr_stage_patch(
            rt64
            "${DKR_RT64_SOURCE}"
            android-buffer-lifecycle
            "${DKRPORT_ROOT}/patches/android/buffer-worker-lifecycle.patch"
            src/render/rt64_buffer_uploader.cpp
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/android-buffer-lifecycle"
            android-small-upload
            "${DKRPORT_ROOT}/patches/android/buffer-small-upload.patch"
            src/render/rt64_buffer_uploader.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-small-upload/src/render/rt64_buffer_uploader.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/render;${DKRPORT_ROOT}/runtime-recomp/src/game"
        )
        dkr_stage_patch(
            rt64
            "${DKR_RT64_SOURCE}"
            android-background-priority
            "${DKRPORT_ROOT}/patches/android/background-shader-priority.patch"
            src/common/rt64_thread.cpp
        )
        dkr_stage_patch(
            rt64
            "${DKR_RT64_SOURCE}"
            android-texture-memory
            "${DKRPORT_ROOT}/patches/android/texture-memory-pressure.patch"
            src/render/rt64_texture_cache.cpp
        )
        target_include_directories(
            rt64
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/android-vulkan-surface/src/contrib/plume"
        )
        # Every composed plume source must see the same staged class layout.
        target_include_directories(
            plume
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/android-vulkan-surface/src/contrib/plume"
        )
    else()
        set(DKR_RESOURCE_PATCH_SOURCE "${DKR_RT64_SOURCE}")
    endif()
    # Compose with Android's existing cache-budget stage without changing its
    # memory policy. Namespace low-mip placeholders by their owning pack.
    if(ANDROID)
        set(DKR_TEXTURE_LAYER_CACHE_SOURCE "${CMAKE_BINARY_DIR}/generated/android-texture-memory")
    else()
        set(DKR_TEXTURE_LAYER_CACHE_SOURCE "${DKR_RT64_SOURCE}")
    endif()
    dkr_stage_patch(
        rt64
        "${DKR_TEXTURE_LAYER_CACHE_SOURCE}"
        texture-layer-mip-cache
        "${DKRPORT_ROOT}/patches/rt64/texture-layer-mip-cache.patch"
        src/render/rt64_texture_cache.cpp
    )
    set_source_files_properties(
        "${CMAKE_BINARY_DIR}/generated/texture-layer-mip-cache/src/render/rt64_texture_cache.cpp"
        TARGET_DIRECTORY rt64
        PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/render;${CMAKE_CURRENT_LIST_DIR}/src/game"
    )
    dkr_stage_patch(
        rt64
        "${DKR_RESOURCE_PATCH_SOURCE}"
        performance-renderer
        "${DKRPORT_ROOT}/patches/performance/renderer-workers.patch"
        src/hle/rt64_application.cpp
    )
    if(ANDROID)
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/performance-renderer"
            android-transfer-qualification
            "${DKRPORT_ROOT}/patches/android/renderer-transfer-qualification.patch"
            src/hle/rt64_application.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-transfer-qualification/src/hle/rt64_application.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES
                INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
                COMPILE_OPTIONS "-include;render_resource_policy.hpp"
        )
    endif()
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        performance-pacing
        "${DKRPORT_ROOT}/patches/performance/presentation-wait.patch"
        src/common/rt64_timer.cpp
    )
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        performance-measurements
        "${DKRPORT_ROOT}/patches/performance/renderer-measurements.patch"
        src/hle/rt64_state.cpp
        src/hle/rt64_framebuffer.cpp
        src/render/rt64_render_worker.cpp
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/performance-measurements"
        framebuffer-snapshot-extent
        "${DKRPORT_ROOT}/patches/rt64/staged/0018-framebuffer-snapshot-extent.patch"
        src/hle/rt64_framebuffer.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    if(ANDROID)
        set(DKR_VULKAN_MEASURE_SOURCE "${CMAKE_BINARY_DIR}/generated/android-vulkan-descriptors")
    else()
        set(DKR_VULKAN_MEASURE_SOURCE "${DKR_RT64_SOURCE}")
    endif()
    dkr_stage_patch(
        plume
        "${DKR_VULKAN_MEASURE_SOURCE}"
        performance-vulkan-measurements
        "${DKRPORT_ROOT}/patches/performance/vulkan-measurements.patch"
        src/contrib/plume/plume_vulkan.cpp
    )
    if((WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND NOT DKR_ANDROID_RENDER_QUALIFICATION)
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/performance-vulkan-measurements"
            rt64-vulkan-software-device
            "${DKRPORT_ROOT}/patches/rt64/staged/0017-select-vulkan-cpu-device.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/rt64-vulkan-software-device"
            rt64-vulkan-clipped-rectangles
            "${DKRPORT_ROOT}/patches/rt64/staged/0022-clip-vulkan-rectangles.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        target_include_directories(plume PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    endif()
    if(ANDROID)
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/performance-vulkan-measurements"
            android-mapped-memory
            "${DKRPORT_ROOT}/patches/android/vulkan-mapped-memory.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-mapped-memory"
            android-resource-failures
            "${DKRPORT_ROOT}/patches/android/vulkan-resource-failures.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-resource-failures"
            android-capability-preflight
            "${DKRPORT_ROOT}/patches/android/vulkan-capability-preflight.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        configure_file(
            "${CMAKE_BINARY_DIR}/generated/android-vulkan-surface/src/contrib/plume/plume_vulkan.h"
            "${CMAKE_BINARY_DIR}/generated/android-capability-preflight/src/contrib/plume/plume_vulkan.h"
            COPYONLY
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-capability-preflight"
            android-surface-recovery
            "${DKRPORT_ROOT}/patches/android/vulkan-surface-recovery.patch"
            src/contrib/plume/plume_vulkan.cpp
            src/contrib/plume/plume_vulkan.h
        )
        target_include_directories(
            rt64
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/android-surface-recovery/src/contrib/plume"
        )
        target_include_directories(
            plume
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/android-surface-recovery/src/contrib/plume"
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-surface-recovery"
            android-copy-contract
            "${DKRPORT_ROOT}/patches/android/vulkan-copy-contract.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        configure_file(
            "${CMAKE_BINARY_DIR}/generated/android-surface-recovery/src/contrib/plume/plume_vulkan.h"
            "${CMAKE_BINARY_DIR}/generated/android-copy-contract/src/contrib/plume/plume_vulkan.h"
            COPYONLY
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-copy-contract"
            android-pipeline-cache
            "${DKRPORT_ROOT}/patches/android/vulkan-pipeline-cache.patch"
            src/contrib/plume/plume_vulkan.cpp
            src/contrib/plume/plume_vulkan.h
        )
        target_include_directories(
            rt64
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/android-pipeline-cache/src/contrib/plume"
        )
        target_include_directories(
            plume
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/android-pipeline-cache/src/contrib/plume"
        )
    endif()
    if(ANDROID OR DKR_ANDROID_RENDER_QUALIFICATION)
        if(ANDROID)
            set(DKR_PASS_PATCH_SOURCE "${CMAKE_BINARY_DIR}/generated/android-pipeline-cache")
            set(DKR_PASS_HEADER_SOURCE "${DKR_PASS_PATCH_SOURCE}/src/contrib/plume")
        else()
            set(DKR_PASS_PATCH_SOURCE "${CMAKE_BINARY_DIR}/generated/performance-vulkan-measurements")
            set(DKR_PASS_HEADER_SOURCE "${DKR_RT64_SOURCE}/src/contrib/plume")
        endif()
        dkr_stage_patch(
            plume
            "${DKR_PASS_PATCH_SOURCE}"
            android-pass-retention
            "${DKRPORT_ROOT}/patches/android/vulkan-pass-retention.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-pass-retention/src/contrib/plume/plume_vulkan.cpp"
            TARGET_DIRECTORY plume
            PROPERTIES
                INCLUDE_DIRECTORIES
                    "${DKR_PASS_HEADER_SOURCE};${DKR_RT64_SOURCE}/src/contrib/plume;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        configure_file(
            "${DKR_PASS_HEADER_SOURCE}/plume_vulkan.h"
            "${CMAKE_BINARY_DIR}/generated/android-pass-retention/src/contrib/plume/plume_vulkan.h"
            COPYONLY
        )
        dkr_stage_patch(
            plume
            "${CMAKE_BINARY_DIR}/generated/android-pass-retention"
            android-read-barriers
            "${DKRPORT_ROOT}/patches/android/vulkan-read-barriers.patch"
            src/contrib/plume/plume_vulkan.cpp
            src/contrib/plume/plume_vulkan.h
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-read-barriers/src/contrib/plume/plume_vulkan.cpp"
            TARGET_DIRECTORY plume
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/contrib/plume;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        target_include_directories(
            plume
            BEFORE
            PRIVATE
                "${CMAKE_BINARY_DIR}/generated/android-read-barriers/src/contrib/plume"
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        target_include_directories(
            rt64
            BEFORE
            PRIVATE
                "${CMAKE_BINARY_DIR}/generated/android-read-barriers/src/contrib/plume"
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        dkr_stage_patch(
            rt64
            "${DKR_RT64_SOURCE}"
            android-depth-pass-retention
            "${DKRPORT_ROOT}/patches/android/render-pass-retention.patch"
            src/render/rt64_framebuffer_renderer.cpp
        )
    endif()
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        performance-present-wait
        "${DKRPORT_ROOT}/patches/performance/present-queue-wait.patch"
        src/hle/rt64_present_queue.cpp
    )
    if(ANDROID)
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/performance-present-wait"
            android-present-ownership
            "${DKRPORT_ROOT}/patches/android/present-surface-ownership.patch"
            src/hle/rt64_present_queue.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-present-ownership/src/hle/rt64_present_queue.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
    endif()
    if(DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST)
        if(ANDROID AND DKR_EXPERIMENTAL_RENDER_QUALIFICATION)
            message(FATAL_ERROR "Private rollback GPU qualification is desktop only")
        endif()
        # Compose rollback retirement AFTER Android's surface ownership fix.
        # Neither feature may replace the other's staged present queue.
        set(DKR_ROLLBACK_PRESENT_SOURCE "${CMAKE_BINARY_DIR}/generated/performance-present-wait")
        if(ANDROID)
            set(DKR_ROLLBACK_PRESENT_SOURCE "${CMAKE_BINARY_DIR}/generated/android-present-ownership")
        endif()
        dkr_stage_patch(
            rt64
            "${DKR_ROLLBACK_PRESENT_SOURCE}"
            experimental-present-queue
            "${DKRPORT_ROOT}/patches/netplay/experimental-present-queue.patch"
            src/hle/rt64_present_queue.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/experimental-present-queue/src/hle/rt64_present_queue.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/performance-measurements"
            experimental-present-state
            "${DKRPORT_ROOT}/patches/netplay/experimental-present-state.patch"
            src/hle/rt64_state.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/experimental-present-state/src/hle/rt64_state.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
    endif()
    if(ANDROID)
        set(DKR_ANDROID_STATE_SOURCE "${CMAKE_BINARY_DIR}/generated/performance-measurements")
        if(DKR_EXPERIMENTAL_RACE_TEST)
            set(DKR_ANDROID_STATE_SOURCE "${CMAKE_BINARY_DIR}/generated/experimental-present-state")
        endif()
        dkr_stage_patch(
            rt64
            "${DKR_ANDROID_STATE_SOURCE}"
            android-frame-budget
            "${DKRPORT_ROOT}/patches/android/frame-budget.patch"
            src/hle/rt64_state.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-frame-budget/src/hle/rt64_state.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        include("${CMAKE_CURRENT_LIST_DIR}/cmake/android/PreRotation.cmake")
    endif()
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        performance-workload-wait
        "${DKRPORT_ROOT}/patches/performance/workload-queue-wait.patch"
        src/hle/rt64_workload_queue.cpp
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/performance-workload-wait"
        water-renderer-history
        "${DKRPORT_ROOT}/patches/performance/water-renderer-history.patch"
        src/hle/rt64_workload_queue.cpp
    )
    set_source_files_properties(
        "${CMAKE_BINARY_DIR}/generated/water-renderer-history/src/hle/rt64_workload_queue.cpp"
        TARGET_DIRECTORY rt64
        PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
    )
    if(DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST)
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/water-renderer-history"
            experimental-workload-history
            "${DKRPORT_ROOT}/patches/netplay/experimental-workload-history.patch"
            src/hle/rt64_workload_queue.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/experimental-workload-history/src/hle/rt64_workload_queue.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
    endif()
    if(ANDROID)
        set(DKR_ANDROID_WORKLOAD_SOURCE "${CMAKE_BINARY_DIR}/generated/water-renderer-history")
        if(DKR_EXPERIMENTAL_RACE_TEST)
            set(DKR_ANDROID_WORKLOAD_SOURCE "${CMAKE_BINARY_DIR}/generated/experimental-workload-history")
        endif()
        dkr_stage_patch(
            rt64
            "${DKR_ANDROID_WORKLOAD_SOURCE}"
            android-render-idle-priority
            "${DKRPORT_ROOT}/patches/android/render-idle-priority.patch"
            src/hle/rt64_workload_queue.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-render-idle-priority/src/hle/rt64_workload_queue.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
    endif()
    if(ANDROID OR DKR_ANDROID_RENDER_QUALIFICATION)
        if(ANDROID)
            set(DKR_STAGE_TIMING_SOURCE "${CMAKE_BINARY_DIR}/generated/android-render-idle-priority")
        else()
            set(DKR_STAGE_TIMING_SOURCE "${CMAKE_BINARY_DIR}/generated/water-renderer-history")
        endif()
        dkr_stage_patch(
            rt64
            "${DKR_STAGE_TIMING_SOURCE}"
            android-render-stage-timing
            "${DKRPORT_ROOT}/patches/android/render-stage-timing.patch"
            src/hle/rt64_workload_queue.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/android-render-stage-timing/src/hle/rt64_workload_queue.cpp"
            TARGET_DIRECTORY rt64
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
    endif()
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        performance-shader-wait
        "${DKRPORT_ROOT}/patches/performance/shader-cache-wait.patch"
        src/render/rt64_raster_shader_cache.cpp
    )
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        water-scroll-interpolation
        "${DKRPORT_ROOT}/patches/performance/water-scroll-interpolation.patch"
        src/hle/rt64_game_frame.cpp
    )
    set_source_files_properties(
        "${CMAKE_BINARY_DIR}/generated/performance-renderer/src/hle/rt64_application.cpp"
        TARGET_DIRECTORY rt64
        PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/hle;${CMAKE_CURRENT_LIST_DIR}/src/game"
    )
    # Forced include applies only to this isolated translation unit.
    if(MSVC)
        set_property(
            SOURCE
                "${CMAKE_BINARY_DIR}/generated/performance-renderer/src/hle/rt64_application.cpp"
                TARGET_DIRECTORY
                rt64
            APPEND
            PROPERTY COMPILE_OPTIONS /FIrender_resource_policy.hpp
        )
    else()
        set_property(
            SOURCE
                "${CMAKE_BINARY_DIR}/generated/performance-renderer/src/hle/rt64_application.cpp"
                TARGET_DIRECTORY
                rt64
            APPEND
            PROPERTY COMPILE_OPTIONS -include render_resource_policy.hpp
        )
    endif()
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/EnhancedWater.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/HleCommandGuard.cmake")
    # Both renderers install prepared texture replacements. Only rollback
    # provides the state, framebuffer and queue inputs for the other hunks.
    set(rt64_chain "${CMAKE_BINARY_DIR}/generated/hle-command-guard")
    set(rt64_texture_chain "${CMAKE_BINARY_DIR}/generated/rt64-render-stability")
    set(render_stability_patch "${DKRPORT_ROOT}/patches/rt64/staged/0001-render-stability.patch")
    if(APPLE AND NOT DKR_ENHANCED_WATER)
        set(render_stability_patch "${DKRPORT_ROOT}/patches/rt64/staged/0006-render-stability-apple.patch")
    endif()
    if(DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST)
        dkr_stage_patch(
            rt64
            "${rt64_chain}"
            rt64-render-stability
            "${render_stability_patch}"
            src/render/rt64_texture_cache.cpp
            src/render/rt64_framebuffer_renderer.cpp
            src/hle/rt64_state.cpp
            src/hle/rt64_workload_queue.cpp
            HEADERS src/render/rt64_generated_mips.h
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${rt64_chain}"
            rt64-present-pacer
            "${DKRPORT_ROOT}/patches/rt64/staged/0003-present-queue-pacer.patch"
            src/hle/rt64_present_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-render-stability"
            rt64-frame-textures
            "${DKRPORT_ROOT}/patches/rt64/staged/0021-frame-textures.patch"
            src/render/rt64_framebuffer_renderer.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        # Upload batching uses the rollback state layout and its tracing hooks.
        dkr_stage_patch(
            rt64
            "${rt64_texture_chain}"
            rt64-software-framebuffer-upload
            "${DKRPORT_ROOT}/patches/rt64/staged/0018-batch-software-framebuffer-uploads.patch"
            src/hle/rt64_state.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${rt64_chain}"
            rt64-software-framebuffer-counters
            "${DKRPORT_ROOT}/patches/rt64/staged/0019-defer-software-framebuffer-counters.patch"
            src/hle/rt64_framebuffer_manager.cpp
            src/render/rt64_native_target.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
    else()
        dkr_stage_patch(
            rt64
            "${rt64_chain}"
            rt64-render-stability
            "${render_stability_patch}"
            src/render/rt64_texture_cache.cpp
            HEADERS src/render/rt64_generated_mips.h
            ONLY_LISTED_FILES
            KEEP_INCLUDE_DIRECTORIES
        )
    endif()
    # Menu preloads rely on the generated-mips overload from render stability.
    dkr_stage_patch(
        rt64
        "${rt64_texture_chain}"
        rt64-prepared-textures
        "${DKRPORT_ROOT}/patches/rt64/staged/0007-prepare-texture-replacements.patch"
        src/render/rt64_texture_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-prepared-textures"
        rt64-reused-texture-databases
        "${DKRPORT_ROOT}/patches/rt64/staged/0008-reuse-texture-pack-databases.patch"
        src/render/rt64_texture_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-reused-texture-databases"
        rt64-batched-menu-preloads
        "${DKRPORT_ROOT}/patches/rt64/staged/0009-batch-menu-texture-preloads.patch"
        src/render/rt64_texture_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-batched-menu-preloads"
        rt64-warm-replacement-images
        "${DKRPORT_ROOT}/patches/rt64/staged/0020-warm-replacement-images.patch"
        src/render/rt64_texture_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    # Android's earlier memory-pressure stage replaces the eviction loop.
    # Keep its dynamic budget when deciding whether animation frames can stay resident.
    set(animation_residency_patch "${DKRPORT_ROOT}/patches/rt64/staged/0022-animation-residency.patch")
    if(ANDROID)
        set(animation_residency_patch "${DKRPORT_ROOT}/patches/rt64/staged/0022-animation-residency-android.patch")
    endif()
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-warm-replacement-images"
        rt64-animation-residency
        "${animation_residency_patch}"
        src/render/rt64_texture_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-animation-residency"
        rt64-opening-texture-fence
        "${DKRPORT_ROOT}/patches/rt64/staged/0024-opening-texture-fence.patch"
        src/render/rt64_texture_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${rt64_chain}"
        rt64-raster-compile-wakeups
        "${DKRPORT_ROOT}/patches/rt64/staged/0011-raster-compile-wakeups.patch"
        src/render/rt64_raster_shader_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-raster-compile-wakeups"
        rt64-raster-warmup
        "${DKRPORT_ROOT}/patches/rt64/staged/0015-warm-common-raster-keys.patch"
        src/render/rt64_raster_shader_cache.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    # The queue patches require the rollback retirement and pacing stages.
    # Keep the original queues for builds without those stages.
    if(DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST)
        dkr_stage_patch(
            rt64
            "${rt64_chain}"
            rt64-ready-waits
            "${DKRPORT_ROOT}/patches/rt64/staged/0010-renderer-ready-waits.patch"
            src/hle/rt64_present_queue.cpp
            src/hle/rt64_workload_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-ready-waits"
            rt64-workload-pass-profile
            "${DKRPORT_ROOT}/patches/rt64/staged/0013-profile-workload-render-passes.patch"
            src/hle/rt64_workload_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-ready-waits"
            rt64-present-trace
            "${DKRPORT_ROOT}/patches/rt64/staged/0020-trace-presented-frame-source.patch"
            src/hle/rt64_present_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-workload-pass-profile"
            rt64-workload-trace
            "${DKRPORT_ROOT}/patches/rt64/staged/0021-trace-raster-workloads.patch"
            src/hle/rt64_workload_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-present-trace"
            rt64-delivery26
            "${DKRPORT_ROOT}/patches/rt64/staged/rt64-delivery26.patch"
            src/hle/rt64_present_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-workload-trace"
            rt64-interpolation26
            "${DKRPORT_ROOT}/patches/rt64/staged/rt64-interpolation26.patch"
            src/hle/rt64_workload_queue.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
        # RT64 otherwise builds as C++17. These two translation units use
        # atomic_ref to retain the queue layout shared with the rest of RT64.
        set_property(
            SOURCE
                "${CMAKE_BINARY_DIR}/generated/rt64-delivery26/src/hle/rt64_present_queue.cpp"
                "${CMAKE_BINARY_DIR}/generated/rt64-interpolation26/src/hle/rt64_workload_queue.cpp"
                TARGET_DIRECTORY
                rt64
            APPEND
            PROPERTY COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/std:c++20,-std=c++20>"
        )
    endif()
    if(DKR_ENHANCED_WATER)
        dkr_stage_patch(
            rt64
            "${rt64_chain}"
            rt64-water-pipeline-keys
            "${DKRPORT_ROOT}/patches/rt64/staged/0012-water-pipeline-keys.patch"
            src/render/rt64_water_renderer.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
    endif()
    if((DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST) AND DKR_ENHANCED_WATER)
        dkr_stage_patch(
            rt64
            "${CMAKE_BINARY_DIR}/generated/rt64-frame-textures"
            rt64-water-sample-support
            "${DKRPORT_ROOT}/patches/rt64/staged/0014-reuse-water-sample-support.patch"
            src/render/rt64_framebuffer_renderer.cpp
            KEEP_INCLUDE_DIRECTORIES
        )
    endif()
    dkr_stage_patch(
        rt64
        "${rt64_chain}"
        rt64-vehicle-transform
        "${DKRPORT_ROOT}/patches/rt64/staged/0002-vehicle-transform-processor.patch"
        src/render/rt64_transform_processor.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${rt64_chain}"
        rt64-texture-capture
        "${DKRPORT_ROOT}/patches/rt64/staged/0004-texture-capture-observer.patch"
        src/hle/rt64_rdp_tmem.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${CMAKE_BINARY_DIR}/generated/rt64-texture-capture"
        rt64-water-frame-alias
        "${DKRPORT_ROOT}/patches/rt64/staged/0023-water-frame-alias.patch"
        src/hle/rt64_rdp_tmem.cpp
        KEEP_INCLUDE_DIRECTORIES
    )
    dkr_stage_patch(
        rt64
        "${DKR_RT64_SOURCE}"
        rt64-review-editor
        "${DKRPORT_ROOT}/patches/rt64/staged/0005-review-editor-imgui.patch"
        src/contrib/imgui/imgui_widgets.cpp
        HEADERS src/contrib/imgui/imstb_textedit.h
        KEEP_INCLUDE_DIRECTORIES
    )
    if(MSVC AND TARGET rt64)
        # RT64 enables /MP internally. Ensure all compiler workers serialize
        # writes to the target PDB so clean RelWithDebInfo builds are reliable.
        target_compile_options(rt64 PRIVATE /FS)
    endif()
endif()

# The mod, magic-code and vehicle libraries need no generated payload, so they
# exist in every configure: host builds compile and test them too.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/LegacyMods.cmake")
target_link_libraries(DKRLegacyImportLibrary PUBLIC DKROnlineStabilityCore)
include(cmake/CharacterPortraits.cmake)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/CustomMagicCodes.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/GuestHooks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/GuestSymbols.cmake")
dkr_guest_symbols(DKRNetplayCore)
if(TARGET DKREnhancedWaterPolicyTests)
    dkr_guest_symbols(DKREnhancedWaterPolicyTests)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/cmake/CustomVehicles.cmake")
foreach(config IN ITEMS Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(
        DKRLegacyModWorker
        PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}/libexec/dkr-r"
    )
endforeach()

if(DKR_RUNTIME_BUILD_GENERATED OR DKR_RUNTIME_BUILD_RT64 OR BUILD_TESTING)
    add_library(DKRLauncherQr STATIC third_party/qrcodegen/qrcodegen.c)
    target_include_directories(DKRLauncherQr PUBLIC third_party/qrcodegen)
    set_target_properties(DKRLauncherQr PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

set(DKR_REGIONAL_PAYLOAD_DIR "" CACHE PATH "Prepared Japanese offline CPU payloads")
if(DKR_RUNTIME_BUILD_GENERATED)
    set(DKR_V80_SYMBOL_MAP "${CMAKE_BINARY_DIR}/generated/dkr_v80_symbol_map.hpp")
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/RevisionSymbolMap.cmake")
    dkr_generate_revision_symbol_map("${DKR_GENERATED_SOURCE_V80}" "dkr_v80_" "${DKR_V80_SYMBOL_MAP}")

    # Each ROM revision contributes only its generated CPU payload. The
    # frontend, renderer, audio, input, netplay and settings runtime are linked
    # exactly once into DKRPortGame below. The alternate payload is namespaced
    # at compile time so protected generated output remains untouched.
    function(dkr_add_recompiled_payload TARGET_NAME REVISION SOURCE_DIR WRAPPER)
        set(FORCE_INCLUDE "${ARGV4}")
        set(regional FALSE)
        if(REVISION STREQUAL "jpn.v79" OR REVISION STREQUAL "pal.v80")
            set(regional TRUE)
        else()
            dkr_stage_magic_code_payload(SOURCE_DIR "${SOURCE_DIR}" "${REVISION}")
        endif()
        file(GLOB_RECURSE GENERATED_C CONFIGURE_DEPENDS "${SOURCE_DIR}/*.c")
        file(GLOB_RECURSE GENERATED_CXX CONFIGURE_DEPENDS "${SOURCE_DIR}/*.cpp")
        set(GENERATED_FILES ${GENERATED_C} ${GENERATED_CXX})
        if(NOT regional)
            dkr_apply_guest_hooks(GENERATED_FILES "${SOURCE_DIR}" "${REVISION}" funcs)
        endif()
        list(LENGTH GENERATED_FILES GENERATED_COUNT)
        if(GENERATED_COUNT EQUAL 0)
            message(FATAL_ERROR "No N64Recomp output was found under ${SOURCE_DIR} for US " "revision ${REVISION}.")
        endif()

        set(REQUIRED_INPUT_HOOKS
            "dkr_scheduler_keep_host_tasks"
            "dkr_resolve_follow_camera"
            "dkr_modern_camera_restore"
            "dkr_netplay_prepare_controller_init"
            "dkr_netplay_resolve_authored_input_frame"
            "dkr_legacy_scene_begin"
            "dkr_legacy_asset_api"
            "dkr_legacy_pi_start_dma"
            "dkr_legacy_track_menu"
            "dkr_legacy_character_event"
            "dkr_legacy_character_ai_event"
            "dkr_legacy_character_menu"
            "dkr_legacy_character_portrait_lookup"
            "dkr_legacy_character_hud_bind"
            "dkr_legacy_character_hud_unbind"
            "dkr_legacy_character_hud_lookup"
            "dkr_legacy_character_cinematic_id"
            "dkr_legacy_character_cinematic_portrait"
            "dkr_legacy_character_race_sound"
            "dkr_legacy_character_play_sound"
        )
        if(regional)
            # This payload intentionally excludes online and native code-mod dispatch.
            set(REQUIRED_INPUT_HOOKS
                dkr_scheduler_keep_host_tasks
                dkr_modern_camera_restore
                dkr_resolve_follow_camera
                dkr_legacy_asset_api
            )
        endif()
        foreach(REQUIRED_INPUT_HOOK IN LISTS REQUIRED_INPUT_HOOKS)
            set(REQUIRED_INPUT_HOOK_FOUND FALSE)
            foreach(GENERATED_FILE IN LISTS GENERATED_FILES)
                file(STRINGS "${GENERATED_FILE}" GENERATED_HOOK_MATCH REGEX "${REQUIRED_INPUT_HOOK}" LIMIT_COUNT 1)
                if(GENERATED_HOOK_MATCH)
                    set(REQUIRED_INPUT_HOOK_FOUND TRUE)
                    break()
                endif()
            endforeach()
            if(NOT REQUIRED_INPUT_HOOK_FOUND)
                message(
                    FATAL_ERROR
                    "The US v${REVISION} generated payload is stale: required "
                    "Patch Pipeline hook ${REQUIRED_INPUT_HOOK} is missing under "
                    "${SOURCE_DIR}. Regenerate it from the matching policy before "
                    "building the unified runtime."
                )
            endif()
        endforeach()

        add_library(${TARGET_NAME} STATIC ${GENERATED_FILES} "${WRAPPER}")
        target_compile_features(${TARGET_NAME} PRIVATE c_std_11)
        target_include_directories(
            ${TARGET_NAME}
            PRIVATE
                "${DKRPORT_ROOT}/include"
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
                "${DKR_RECOMP_SOURCE}/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/librecomp/include"
                "${SOURCE_DIR}"
        )
        if(MSVC)
            target_compile_options(
                ${TARGET_NAME}
                PRIVATE /FS /permissive- /wd4068 /wd4101 /wd4189 /wd4244 /wd4267 /wd4702
            )
            if(NOT FORCE_INCLUDE STREQUAL "")
                target_compile_options(${TARGET_NAME} PRIVATE "/FI${FORCE_INCLUDE}")
            endif()
        else()
            target_compile_options(
                ${TARGET_NAME}
                PRIVATE
                    -fno-strict-aliasing
                    -Wno-unused-but-set-variable
                    -Wno-unused-variable
                    -Wno-implicit-function-declaration
            )
            if(NOT FORCE_INCLUDE STREQUAL "")
                target_compile_options(${TARGET_NAME} PRIVATE -include "${FORCE_INCLUDE}")
            endif()
        endif()
        math(EXPR TOTAL_GENERATED_COUNT "${DKR_GENERATED_FILE_COUNT} + ${GENERATED_COUNT}")
        set(DKR_GENERATED_FILE_COUNT "${TOTAL_GENERATED_COUNT}" PARENT_SCOPE)
    endfunction()

    dkr_add_recompiled_payload(
        DKRRecompiledFuncsV77 77 "${DKR_GENERATED_SOURCE_V77}"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/game_payload_v77.cpp"
    )
    dkr_add_recompiled_payload(
        DKRRecompiledFuncsV80 80 "${DKR_GENERATED_SOURCE_V80}"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/game_payload_v80.cpp"
        "${DKR_V80_SYMBOL_MAP}"
    )
    if(DKR_REGIONAL_PAYLOAD_DIR)
        set(payload_dir "${DKR_REGIONAL_PAYLOAD_DIR}/jpn.v79/RecompiledFuncs")
        set(symbol_map "${CMAKE_BINARY_DIR}/generated/dkr_jpn_v79_symbol_map.hpp")
        dkr_generate_revision_symbol_map("${payload_dir}" "dkr_jpn_v79_" "${symbol_map}")
        dkr_add_recompiled_payload(
            DKRRecompiled_jpn_v79 jpn.v79 "${payload_dir}"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/game_payload_v80.cpp" "${symbol_map}"
        )
        target_compile_definitions(DKRRecompiled_jpn_v79 PRIVATE DKR_PAYLOAD_jpn_v79=1)
    endif()
endif()

# DKRPortGameCore holds every game TU and its compile settings. Only the
# RSPRecomp output needs a generated payload, so RT64 host builds without one
# (the host-full-nogen preset) compile the core too. DKRPortGame links the core
# with the recompiled payloads into DKR-R.
if(DKR_RUNTIME_BUILD_GENERATED OR DKR_RUNTIME_BUILD_RT64)
    set(DKR_GENERATED_RSP "")
    if(DKR_RUNTIME_BUILD_GENERATED)
        file(GLOB DKR_GENERATED_RSP CONFIGURE_DEPENDS "${DKR_GENERATED_RSP_SOURCE}/*.cpp")
        if(NOT DKR_GENERATED_RSP)
            message(
                FATAL_ERROR
                "No RSPRecomp output was found under ${DKR_GENERATED_RSP_SOURCE}. "
                "Run Generate-DKR-RSP.cmd first."
            )
        endif()
    endif()
    set(DKR_GAME_SOURCES
        src/game/runtime_code_mods.cpp
        src/game/time_trial/session.cpp
        src/game/audio_equalizer.cpp
        # The policy's asset hooks call into these with or without RT64; the
        # table logic itself is DKRCustomTracksCore, via DKRLegacyModLaunch.
        src/game/custom_tracks_hooks.cpp
        # A custom track's MP3/WAV music, played over its silent carrier song.
        src/game/custom_music.cpp
        src/game/soundtrack/library.cpp
        src/game/soundtrack/runtime.cpp
        src/game/mods/magic_codes_menu.cpp
        src/game/custom_music_decode.cpp
        src/game/dkr_save_codec.cpp
        src/game/game_payload.cpp
        src/game/game_main.cpp
        src/game/game_registration.cpp
        src/game/null_renderer.cpp
        src/game/presentation_identity.cpp
        src/game/water_profile.cpp
        src/game/rev_a_asset_mutex.cpp
        src/game/rom_revision.cpp
        src/game/renderer_snapshot.cpp
        src/game/runtime_enhancements.cpp
        src/game/camera_obstruction.cpp
        src/game/modern_camera.cpp
        src/game/modern_cam/modern_cam.c
        src/game/runtime_hud_layout.cpp
        src/game/runtime_audio_controls.cpp
        src/game/runtime_input.cpp
        src/game/runtime_magic_codes.cpp
        src/game/runtime_legacy_mods.cpp
        src/game/runtime_netplay.cpp
        src/game/runtime_platform.cpp
        src/game/runtime_quick_restart.cpp
        src/game/controller_feedback/input_client.cpp
        src/game/save_manager.cpp
        src/game/runtime_save_routing.cpp
        src/game/runtime_portable.cpp
        src/game/runtime_stubs.cpp
        src/game/startup_flow.cpp
        src/game/runtime_support.cpp
        src/game/runtime_telemetry.cpp
        src/game/software_pacing.cpp
        src/game/startup_performance.cpp
        src/game/virtual_pak.cpp
        src/game/mod_store.cpp
        src/game/mod_store_names.cpp
        src/game/mod_store_install.cpp
        src/game/vehicle_world.cpp
        src/game/render_heap_support.cpp
        src/game/texture_dump.cpp
        src/game/achievements.cpp
        src/game/achievement_catalogue.cpp
        src/game/eight_humans/runtime.cpp
        src/game/party_runtime.cpp
        src/game/invite_handoff.cpp
        src/game/store_vehicle_adapter.cpp
        src/game/producer_snapshot.cpp
        ${DKR_GENERATED_RSP}
    )
    # Identical contact arithmetic in native and owned adapters. In particular,
    # do not allow an ARM-only fused multiply/add to change rollback contacts.
    if(MSVC)
        set_property(
            SOURCE src/game/camera_obstruction.cpp tests/replay_probe/probe_native.c
            APPEND
            PROPERTY COMPILE_OPTIONS /fp:strict
        )
    else()
        set_property(
            SOURCE src/game/camera_obstruction.cpp tests/replay_probe/probe_native.c
            APPEND
            PROPERTY COMPILE_OPTIONS -ffp-contract=off ${DKR_SIMULATION_WRAP_OPTIONS}
        )
    endif()
    if(APPLE AND NOT IOS AND DKR_RUNTIME_BUILD_RT64)
        list(APPEND DKR_GAME_SOURCES src/game/runtime_metal_layer.mm)
    endif()
    if(IOS)
        list(APPEND DKR_GAME_SOURCES src/android/mobile_ui.cpp)
    endif()
    if(DKR_LEGACY_QUALIFICATION)
        list(APPEND DKR_GAME_SOURCES src/game/legacy_runtime_qualification.cpp)
    endif()
    if(DKR_REPLAY_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST)
        list(APPEND DKR_GAME_SOURCES src/game/replay_probe_capture.cpp)
    endif()
    if(DKR_REPLAY_QUALIFICATION)
        set_property(
            SOURCE src/game/runtime_netplay.cpp src/game/custom_tracks_hooks.cpp src/game/replay_probe_capture.cpp
            APPEND
            PROPERTY COMPILE_DEFINITIONS DKR_REPLAY_QUALIFICATION=1
        )
    endif()
    if(DKR_EXPERIMENTAL_RACE_TEST)
        list(APPEND DKR_GAME_SOURCES src/game/netplay/experimental_runtime.cpp)
    else()
        # save_manager.cpp uses the online Controller Pak codec; the owned
        # rollback build provides it through ExperimentalOwnedGame instead.
        list(APPEND DKR_GAME_SOURCES src/game/netplay/experimental_pak.cpp)
    endif()
    if(DKR_RUNTIME_BUILD_RT64)
        list(
            APPEND DKR_GAME_SOURCES
            src/game/hud_basic_settings.cpp
            src/game/f3ddkr_rt64.cpp
            src/game/local_scenery_rt64.cpp
            src/game/online_view_rt64.cpp
            src/game/online_nameplates_rt64.cpp
            src/game/generated/jumpman_font.c
            src/game/generated/racing_banana_font.c
            src/game/generated/selawik_font.c
            src/game/rt64_renderer.cpp
            src/game/graphics_launch.cpp
            src/game/runtime_crt_overlay.cpp
            src/game/runtime_rice_texture_import.cpp
            src/game/runtime_texture_packs.cpp
            src/game/runtime_ui.cpp
            src/game/track_lab/editor.cpp
            src/game/track_lab/export.cpp
            src/game/track_lab/import.cpp
            src/game/track_lab/library_ui.cpp
            src/game/track_lab/modelling.cpp
            src/game/track_lab/viewport.cpp
            src/game/track_lab/workshop.cpp
            src/game/vehicle_rt64.cpp
            "${DKR_RT64_SOURCE}/src/contrib/imgui/backends/imgui_impl_sdlrenderer2.cpp"
        )
    endif()
    if(ANDROID)
        list(
            APPEND DKR_GAME_SOURCES
            src/android/android_platform.cpp
            src/android/android_store_http.cpp
            src/android/mobile_ui.cpp
        )
    elseif(IOS)
        list(APPEND DKR_GAME_SOURCES src/ios/apple_store_http.mm)
        set_source_files_properties(src/ios/apple_store_http.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    endif()
    add_library(DKRPortGameCore OBJECT ${DKR_GAME_SOURCES})
    target_link_libraries(DKRPortGameCore PRIVATE DKRLauncherQr)
    if(ANDROID OR IOS)
        target_compile_definitions(DKRPortGameCore PRIVATE DKR_MOBILE_STORE_HTTP)
    endif()
    if(TARGET file_to_c)
        set(preview_source "${CMAKE_CURRENT_LIST_DIR}/assets/speedrunning/AncientLake.jpg")
        set(preview_blob "${CMAKE_CURRENT_BINARY_DIR}/generated/speedrunning_hud_preview")
        add_custom_command(
            OUTPUT "${preview_blob}.c" "${preview_blob}.h"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
            COMMAND file_to_c "${preview_source}" SpeedrunningHudPreview "${preview_blob}.c" "${preview_blob}.h"
            DEPENDS "${preview_source}" file_to_c
            VERBATIM
        )
        target_sources(DKRPortGameCore PRIVATE "${preview_blob}.c")
        foreach(fix IN ITEMS side_b_speedway)
            set(course_fix "${CMAKE_CURRENT_LIST_DIR}/resources/course-fixes/${fix}.zip")
            set(blob "${CMAKE_CURRENT_BINARY_DIR}/generated/${fix}")
            add_custom_command(
                OUTPUT "${blob}.c" "${blob}.h"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
                COMMAND file_to_c "${course_fix}" "dkr_fix_${fix}" "${blob}.c" "${blob}.h"
                DEPENDS "${course_fix}" file_to_c
                VERBATIM
            )
            target_sources(DKRPortGameCore PRIVATE "${blob}.c")
        endforeach()
        set_property(SOURCE src/game/runtime_code_mods.cpp APPEND PROPERTY COMPILE_DEFINITIONS DKR_BUILTIN_COURSE_FIXES)
    endif()
    dkr_guest_symbols(DKRPortGameCore)
    if(NOT DKR_RUNTIME_BUILD_GENERATED)
        # host-full-nogen compiles the shipped configuration, which always has
        # rollback (the owned engines) and local model detail. Their payloads
        # only come with a generated build, so nothing here is linked.
        target_sources(DKRPortGameCore PRIVATE src/game/netplay/experimental_runtime.cpp src/game/local_model_rt64.cpp)
        target_compile_definitions(DKRPortGameCore PRIVATE DKR_EXPERIMENTAL_RACE_TEST=1 DKR_LOCAL_MODEL_DETAIL=1)
    endif()
    if(ANDROID)
        target_link_libraries(DKRPortGameCore PRIVATE SDL2::SDL2 SDL2::SDL2main android log)
    endif()
    if(DKR_RUNTIME_BUILD_GENERATED)
        if(ANDROID)
            add_library(DKRPortGame SHARED)
        else()
            add_executable(DKRPortGame)
        endif()
        # The core's objects, then its link libraries in the order it lists
        # them. LINK_ONLY: the core already compiled their interface sources.
        target_link_libraries(
            DKRPortGame
            PRIVATE DKRPortGameCore "$<LINK_ONLY:$<TARGET_PROPERTY:DKRPortGameCore,LINK_LIBRARIES>>"
        )
        if(WIN32)
            target_sources(DKRPortGame PRIVATE resources/dkr-r.rc)
            string(REPLACE "." "," DKR_RELEASE_RESOURCE_VERSION "${DKR_RELEASE_VERSION_NUMERIC}")
            set_property(
                SOURCE resources/dkr-r.rc
                APPEND
                PROPERTY
                    COMPILE_DEFINITIONS
                        "DKR_RELEASE_VERSION=\"${DKR_RELEASE_VERSION}\""
                        "DKR_RELEASE_RESOURCE_VERSION=${DKR_RELEASE_RESOURCE_VERSION},${DKR_RELEASE_BUILD_NUMBER}"
            )
        endif()
    endif()
    if(MSVC)
        # These new bridge callbacks hold leases across guest scheduler calls.
        # Scheduler termination must unwind them even through C-linkage entrypoints.
        set_property(
            SOURCE src/game/runtime_legacy_mods.cpp src/game/legacy_runtime_qualification.cpp
            APPEND
            PROPERTY COMPILE_OPTIONS /EHs /EHc-
        )
    endif()
    target_include_directories(
        DKRPortGameCore
        PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/src/game"
            "${CMAKE_CURRENT_LIST_DIR}/tests/replay_probe"
            "${CMAKE_CURRENT_LIST_DIR}/third_party/dr_libs"
            "${DKR_RECOMP_SOURCE}/include"
            "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
            "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include"
            "${DKR_MODERN_RUNTIME_SOURCE}/librecomp/include"
            "${DKR_GENERATED_RSP_SOURCE}"
            "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
    )
    target_compile_definitions(
        DKRPortGameCore
        PRIVATE
            DKR_RUNTIME_HAS_RT64=$<BOOL:${DKR_RUNTIME_BUILD_RT64}>
            DKR_LEGACY_QUALIFICATION=$<BOOL:${DKR_LEGACY_QUALIFICATION}>
            DKR_RUNTIME_HAS_SDL3_INPUT_HOST=$<BOOL:${DKR_RUNTIME_BUILD_SDL3_INPUT_HOST}>
            DKR_RELEASE_VERSION="${DKR_RELEASE_VERSION}"
            DKR_NETWORK_RELEASE_VERSION="${DKR_NETWORK_RELEASE_VERSION}"
            DKR_PATCH_POLICY_SHA256="${DKR_PATCH_POLICY_SHA256}"
            NOMINMAX
    )
    # Shared saves and the store read their JSON with nlohmann/json.
    target_include_directories(DKRPortGameCore PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include")
    target_link_libraries(DKRPortGameCore PRIVATE DKRUpdateClient)
    include(cmake/FilePicker.cmake)
    dkr_add_file_picker()
    # The launcher's text, its crash reporter (which brings storage
    # maintenance) and the Mod Store's in-game image overlay.
    dkr_add_localisation()
    include(cmake/CrashReports.cmake)
    option(DKR_DIAGNOSTIC_LOG_DELIVERY "Enable the approved authenticated manual diagnostic service" OFF)
    if(DKR_DIAGNOSTIC_LOG_DELIVERY)
        set_property(SOURCE src/game/mod_store.cpp APPEND PROPERTY COMPILE_DEFINITIONS DKR_DIAGNOSTIC_LOG_DELIVERY=1)
    endif()
    dkr_add_crash_reports()
    target_link_libraries(DKRPortGameCore PRIVATE DKRLocalisation DKRCrashReports)
    target_sources(DKRPortGameCore PRIVATE src/game/mod_store/overlay_images.cpp)
    if(DKR_EXPERIMENTAL_RACE_TEST)
        target_compile_definitions(DKRPortGameCore PRIVATE DKR_EXPERIMENTAL_RACE_TEST=1)
    endif()
    if(NOT MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
        # librecomp's generated RSP vector implementation uses SSE4.1
        # intrinsics on x86-64. GCC and Clang require the target feature to be
        # enabled explicitly, while MSVC exposes these intrinsics by default.
        target_compile_options(DKRPortGameCore PRIVATE -msse4.1)
    endif()
    # Keep the generated payload archives before their shared runtime
    # providers. GNU ld scans static archives from left to right, so placing
    # librecomp first leaves the v1.1 payload's imported OS/compiler helpers
    # unresolved on Linux. MSVC is order-independent, and this ordering keeps
    # both platforms on the same single-runtime link graph.
    if(DKR_RUNTIME_BUILD_GENERATED)
        target_link_libraries(DKRPortGameCore PRIVATE DKRRecompiledFuncsV77 DKRRecompiledFuncsV80)
        if(DKR_REGIONAL_PAYLOAD_DIR)
            target_link_libraries(DKRPortGameCore PRIVATE DKRRecompiled_jpn_v79)
            target_compile_definitions(DKRPortGameCore PRIVATE DKR_HAS_REGIONAL_PAYLOADS=1)
            target_include_directories(DKRPortGameCore PRIVATE "${CMAKE_BINARY_DIR}/generated/regional-symbols")
            # Bind the regional allocator table in the native host adapter.
            # The same pinned source in the owned engine keeps its US mapping.
            set(regional_adapter "${CMAKE_CURRENT_LIST_DIR}/src/game/regional_memory_adapter.hpp")
            if(MSVC)
                set_property(
                    SOURCE src/game/runtime_legacy_mods.cpp
                    APPEND
                    PROPERTY COMPILE_OPTIONS "/FI${regional_adapter}"
                )
            else()
                set_property(
                    SOURCE src/game/runtime_legacy_mods.cpp
                    APPEND
                    PROPERTY COMPILE_OPTIONS -include "${regional_adapter}"
                )
            endif()
        endif()
    endif()
    target_link_libraries(DKRPortGameCore PRIVATE ultramodern librecomp)
    target_link_libraries(DKRPortGameCore PRIVATE DKRNetplayCore)
    target_link_libraries(DKRPortGameCore PRIVATE DKRLegacyModLaunch DKRLegacyGuestIO)
    target_link_libraries(DKRPortGameCore PRIVATE DKRCustomMagicCodes)
    target_link_libraries(DKRPortGameCore PRIVATE DKRCharacterPortraits)
    if(TARGET DKRPortGame)
        add_dependencies(DKRPortGame DKRLegacyModWorker)
    endif()
    if(MSVC)
        target_compile_options(DKRPortGameCore PRIVATE /FS)
        # The SDK 2 schema and workspace pages add template sections to the
        # single launcher TU; extended COFF keeps it under the section limit.
        target_compile_options(DKRPortGameCore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/bigobj>)
    endif()
    if(WIN32)
        target_link_libraries(DKRPortGameCore PRIVATE ws2_32)
    endif()
    if(DKR_RUNTIME_BUILD_RT64 AND TARGET rt64)
        target_include_directories(
            DKRPortGameCore
            PRIVATE
                "$<TARGET_PROPERTY:rt64,INCLUDE_DIRECTORIES>"
                "${DKR_RT64_SOURCE}/src"
                "${DKR_RT64_SOURCE}/src/include"
                "${DKR_RT64_SOURCE}/src/contrib"
                "${DKR_RT64_SOURCE}/src/contrib/hlslpp/include"
                "${DKR_RT64_SOURCE}/src/contrib/plume"
                "${DKR_RT64_SOURCE}/src/contrib/imgui"
                "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-core/src/api"
                "${DKR_RT64_SOURCE}/src/contrib/nativefiledialog-extended/src/include"
                "${CMAKE_BINARY_DIR}/src"
        )
        target_link_libraries(DKRPortGameCore PRIVATE rt64)
        if(APPLE)
            target_include_directories(DKRPortGameCore PRIVATE "${DKR_RT64_SOURCE}/src/contrib/metal-cpp")
        endif()
        if(WIN32)
            target_include_directories(
                DKRPortGameCore
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/include"
            )
            target_link_libraries(DKRPortGameCore PRIVATE SDL2 setupapi)
            if(TARGET DKRPortGame)
                target_link_directories(
                    DKRPortGame
                    PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
                )
                add_custom_command(
                    TARGET DKRPortGame
                    POST_BUILD
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different
                        "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                        "$<TARGET_FILE_DIR:DKRPortGame>/SDL2.dll"
                    VERBATIM
                )
            endif()
        elseif(IOS)
            if(TARGET DKRPortGame)
                dkr_ios_finish(DKRPortGame)
            endif()
        else()
            find_package(SDL2 REQUIRED)
            target_include_directories(DKRPortGameCore PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(DKRPortGameCore PRIVATE ${SDL2_LIBRARIES})
        endif()
        if(TARGET DKRPortGame)
            if(WIN32)
                add_custom_command(
                    TARGET DKRPortGame
                    POST_BUILD
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different
                        "${DKR_RT64_SOURCE}/src/contrib/dxc/bin/x64/dxcompiler.dll"
                        "$<TARGET_FILE_DIR:DKRPortGame>/dxcompiler.dll"
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different "${DKR_RT64_SOURCE}/src/contrib/dxc/bin/x64/dxil.dll"
                        "$<TARGET_FILE_DIR:DKRPortGame>/dxil.dll"
                    VERBATIM
                )
            endif()
            set(DKR_GAME_ASSET_DIRECTORY "$<TARGET_FILE_DIR:DKRPortGame>")
            if(WIN32)
                set(DKR_GAME_ASSET_DIRECTORY "$<TARGET_FILE_DIR:DKRUpdateLauncher>")
            endif()
            add_custom_command(
                TARGET DKRPortGame
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_BINARY_DIR}/dkr-release.json"
                    "${DKR_GAME_ASSET_DIRECTORY}/dkr-release.json"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/Icons"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_LIST_DIR}/../assets/ui/Icons/DKR-R-Logo.bmp"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/Icons/DKR-R-Logo.bmp"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_LIST_DIR}/../assets/ui/Icons/DKR-R-Spinning-Icon.png"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/Icons/DKR-R-Spinning-Icon.png"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_LIST_DIR}/../assets/ui/Icons/DKR-R-Short-Logo.png"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/Icons/DKR-R-Short-Logo.png"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/Backgrounds"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_LIST_DIR}/../assets/ui/Backgrounds/DKR-R-Launcher-Background.png"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/Backgrounds/DKR-R-Launcher-Background.png"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${DKR_GAME_ASSET_DIRECTORY}/assets/filters"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_LIST_DIR}/../assets/filters"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/filters"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${DKR_GAME_ASSET_DIRECTORY}/assets/controllers"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_LIST_DIR}/../assets/controllers/gamecontrollerdb.txt"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/controllers/gamecontrollerdb.txt"
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_LIST_DIR}/../assets/ui/CustomTrackBackgrounds"
                    "${DKR_GAME_ASSET_DIRECTORY}/assets/ui/CustomTrackBackgrounds"
                COMMENT "Staging the DKR-R launcher, graphics and controller assets"
                VERBATIM
            )
        endif()
    endif()
    if(WIN32)
        target_link_libraries(
            DKRPortGameCore
            PRIVATE user32 shell32 dbghelp bcrypt dxgi
        )
    endif()
    if(TARGET DKRPortGame)
        set_target_properties(
            DKRPortGame
            PROPERTIES OUTPUT_NAME "DKR-R" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
        )
        if(WIN32)
            set_target_properties(DKRPortGame PROPERTIES WIN32_EXECUTABLE TRUE)
            set_target_properties(DKRPortGame PROPERTIES OUTPUT_NAME "DKR-R-Runtime")
            if(MSVC)
                # Lavapipe's shader compiler can exceed the default 1 MiB
                # thread stack. Increase the reserve and keep the default commit.
                target_link_options(DKRPortGame PRIVATE /STACK:8388608)
            endif()
            set_target_properties(
                DKRPortGame
                PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/libexec/dkr-r"
            )
            add_dependencies(DKRPortGame DKRUpdateLauncher DKRUpdateHelper)
        endif()
        foreach(config Debug Release RelWithDebInfo MinSizeRel)
            string(TOUPPER "${config}" config_upper)
            set(_dkr_game_output "${CMAKE_BINARY_DIR}/bin/${config}")
            if(WIN32)
                string(APPEND _dkr_game_output "/libexec/dkr-r")
            endif()
            set_target_properties(DKRPortGame PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${_dkr_game_output}")
        endforeach()
    endif()
endif()

add_executable(DKRRuntimeProbe src/runtime_probe.cpp)

set(DKR_EXPERIMENTAL_OWNED_GENERATED
    ""
    CACHE PATH
    "NEW isolated owned CPU Patch Pipeline output; integration targets only"
)
set(DKR_EXPERIMENTAL_OWNED_GENERATED_V80
    ""
    CACHE PATH
    "NEW isolated US Rev A full-scene owned CPU Patch Pipeline output"
)
set(DKR_VISUAL_MODEL_GENERATED_V77 "" CACHE PATH "NEW renderer-only model kernel output for US v1.0")
set(DKR_VISUAL_MODEL_GENERATED_V80 "" CACHE PATH "NEW renderer-only model kernel output for US v1.1")
if(
    DKR_RUNTIME_BUILD_GENERATED
    AND DKR_RUNTIME_BUILD_RT64
    AND DKR_VISUAL_MODEL_GENERATED_V77
    AND DKR_VISUAL_MODEL_GENERATED_V80
)
    include(cmake/LocalModelDetail.cmake)
    dkr_add_local_model_kernel(DKRLocalModelV77 "${DKR_VISUAL_MODEL_GENERATED_V77}" 77)
    dkr_add_local_model_kernel(DKRLocalModelV80 "${DKR_VISUAL_MODEL_GENERATED_V80}" 80)
    target_sources(DKRPortGameCore PRIVATE src/game/local_model_rt64.cpp)
    target_compile_definitions(DKRPortGameCore PRIVATE DKR_LOCAL_MODEL_DETAIL=1)
    target_link_libraries(DKRPortGameCore PRIVATE DKRLocalModelV77 DKRLocalModelV80)
endif()
if(DKR_EXPERIMENTAL_OWNED_GENERATED)
    include(cmake/ExperimentalOwnedGame.cmake)
    include(cmake/OnlineIdentity.cmake)
    file(READ "${DKR_EXPERIMENTAL_OWNED_GENERATED}/manifest.json" primary_manifest)
    string(JSON primary_revision GET "${primary_manifest}" revision)
    if(NOT primary_revision EQUAL 77)
        message(
            FATAL_ERROR
            "Primary owned output must be US v1.0; supply Rev A using DKR_EXPERIMENTAL_OWNED_GENERATED_V80"
        )
    endif()
    dkr_add_experimental_owned_game(DKRExperimentalOwnedGameV77 "${DKR_EXPERIMENTAL_OWNED_GENERATED}")
    set(DKR_OWNED_HAS_V80 0)
    if(DKR_EXPERIMENTAL_OWNED_GENERATED_V80)
        file(READ "${DKR_EXPERIMENTAL_OWNED_GENERATED_V80}/manifest.json" rev_a_manifest)
        string(JSON rev_a_revision GET "${rev_a_manifest}" revision)
        string(JSON rev_a_full_scenes GET "${rev_a_manifest}" full_scenes)
        if(NOT rev_a_revision EQUAL 80 OR NOT rev_a_full_scenes)
            message(FATAL_ERROR "Rev A owned output must be an isolated US v1.1 full-scene engine")
        endif()
        dkr_add_experimental_owned_game(DKRExperimentalOwnedGameV80 "${DKR_EXPERIMENTAL_OWNED_GENERATED_V80}")
        set(DKR_OWNED_HAS_V80 1)
    endif()
    # One checked dispatch boundary; each capsule's bridge/audio/input/native
    # state is private. The stable guest and online backends are not replaced.
    add_library(DKRExperimentalOwnedRegistry STATIC src/game/netplay/experimental_owned_registry.cpp)
    target_compile_features(DKRExperimentalOwnedRegistry PRIVATE cxx_std_20)
    target_include_directories(DKRExperimentalOwnedRegistry PRIVATE tests/replay_probe)
    target_compile_definitions(
        DKRExperimentalOwnedRegistry
        PRIVATE DKR_OWNED_HAS_V77=1 DKR_OWNED_HAS_V80=${DKR_OWNED_HAS_V80}
    )
    target_link_libraries(DKRExperimentalOwnedRegistry PUBLIC DKRExperimentalOwnedGameV77)
    if(DKR_OWNED_HAS_V80)
        target_link_libraries(DKRExperimentalOwnedRegistry PUBLIC DKRExperimentalOwnedGameV80)
    endif()
    add_library(DKRExperimentalOwnedGame INTERFACE)
    target_link_libraries(DKRExperimentalOwnedGame INTERFACE DKRExperimentalOwnedRegistry)
    # The revision contracts are frozen (cmake/OnlineIdentity.cmake); a build
    # without the Rev A engine offers v80 to nobody.
    if(NOT DKR_OWNED_HAS_V80)
        set(DKR_OWNED_BUILD_ID_V80 "")
    endif()
    message(STATUS "Owned rollback contracts: v77 ${DKR_OWNED_BUILD_ID_V77} v80 ${DKR_OWNED_BUILD_ID_V80}")
    target_compile_definitions(
        DKRExperimentalOwnedRegistry
        PRIVATE DKR_OWNED_BUILD_ID_V77="${DKR_OWNED_BUILD_ID_V77}" DKR_OWNED_BUILD_ID_V80="${DKR_OWNED_BUILD_ID_V80}"
    )
    add_executable(
        DKROwnedRevisionRegistryTests
        EXCLUDE_FROM_ALL
        tests/owned_revision_registry_tests.cpp
        tests/memory_probe_test_entries.c
        tests/native_mod_world_test_boundaries.cpp
        src/game/runtime_legacy_mods.cpp
    )
    target_link_libraries(DKROwnedRevisionRegistryTests PRIVATE DKRExperimentalOwnedGame)
    target_include_directories(
        DKROwnedRevisionRegistryTests
        PRIVATE
            src/game
            # Shared native adapters use the production ABI and their explicit
            # bounds checks, not either revision's guarded guest-memory macros.
            # Guarded generated headers remain private to each owned CPU library.
            "${DKR_RECOMP_SOURCE}/include"
            "${DKR_EXPERIMENTAL_OWNED_GENERATED}"
            "${DKR_MODERN_RUNTIME_SOURCE}/librecomp/include"
            "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include"
            "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty/concurrentqueue"
    )
    # Native ModWorld adapters use the ordinary runtime header, just as the
    # executable does. The private generated MEM_* fault trampolines belong
    # only to the revision-isolated owned libraries, never the C++ adapter.
    target_include_directories(DKROwnedRevisionRegistryTests BEFORE PRIVATE "${DKR_RECOMP_SOURCE}/include")
    dkr_guest_symbols(DKROwnedRevisionRegistryTests)
    if(MSVC)
        target_compile_options(DKROwnedRevisionRegistryTests PRIVATE /EHs /EHc-)
    endif()
    target_compile_definitions(DKROwnedRevisionRegistryTests PRIVATE DKR_OWNED_EXPECT_V80=${DKR_OWNED_HAS_V80})
    if(DKR_NETPLAY_WEBRTC)
        add_executable(
            DKRExperimentalOwnedQuickJoinTests
            EXCLUDE_FROM_ALL
            tests/experimental_owned_quick_join_tests.cpp
            tests/native_mod_world_test_boundaries.cpp
            src/game/runtime_legacy_mods.cpp
        )
        target_link_libraries(DKRExperimentalOwnedQuickJoinTests PRIVATE DKRExperimentalOwnedGame)
        target_include_directories(
            DKRExperimentalOwnedQuickJoinTests
            PRIVATE
                "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/librecomp/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty/concurrentqueue"
        )
        target_include_directories(DKRExperimentalOwnedQuickJoinTests BEFORE PRIVATE "${DKR_RECOMP_SOURCE}/include")
        dkr_guest_symbols(DKRExperimentalOwnedQuickJoinTests)
        file(READ "${DKR_EXPERIMENTAL_OWNED_GENERATED}/manifest.json" DKR_OWNED_MANIFEST)
        string(JSON DKR_OWNED_REVISION GET "${DKR_OWNED_MANIFEST}" revision)
        string(
            JSON DKR_OWNED_FULL_SCENES
            ERROR_VARIABLE DKR_OWNED_FULL_SCENES_ERROR
            GET "${DKR_OWNED_MANIFEST}"
            full_scenes
        )
        if(DKR_OWNED_FULL_SCENES_ERROR OR NOT DKR_OWNED_FULL_SCENES)
            set(DKR_OWNED_FULL_SCENES 0)
        else()
            set(DKR_OWNED_FULL_SCENES 1)
        endif()
        # v1.0.11 compiled runtime_ui.cpp without DKR_EXPERIMENTAL_FULL_SCENES
        # (the release chain dropped this per-source define when it relocated
        # the launcher), so its full-scene branches stay off until that is
        # changed on purpose.
        if(DKR_EXPERIMENTAL_RACE_TEST AND NOT DKR_OWNED_FULL_SCENES)
            message(
                FATAL_ERROR
                "Integrated rollback requires the full-scene Patch Pipeline; race-only payloads cannot be shipped here"
            )
        endif()
        target_compile_definitions(
            DKRExperimentalOwnedQuickJoinTests
            PRIVATE DKR_OWNED_TEST_REVISION=${DKR_OWNED_REVISION} DKR_OWNED_FULL_SCENES=${DKR_OWNED_FULL_SCENES}
        )
    endif()
    if(WIN32)
        foreach(owned_check DKROwnedRevisionRegistryTests DKRExperimentalOwnedQuickJoinTests)
            if(TARGET ${owned_check})
                target_link_directories(
                    ${owned_check}
                    PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
                )
                add_custom_command(
                    TARGET ${owned_check}
                    POST_BUILD
                    COMMAND
                        ${CMAKE_COMMAND} -E copy_if_different
                        "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                        "$<TARGET_FILE_DIR:${owned_check}>/SDL2.dll"
                )
            endif()
        endforeach()
    endif()
endif()

# Private real-GPU qualification only. It does not start the launcher, guest
# scheduler, live lobby, or save workers, and is never a release/package target.
# Reuse the reviewed DKR bridge and the exact staged RT64 build; do not create
# a substitute renderer or edit dependency/generated sources for this probe.
if(TARGET DKRPortGame AND (DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST))
    # Private RT64 references arrive after the static core on ELF. An explicit
    # object keeps its retirement seam available without changing stable links.
    target_sources(DKRPortGameCore PRIVATE src/game/netplay/experimental_present_gate.cpp)
    # RT64's staged retirement seam is also used by renderer regression tests.
    # Propagate the narrow implementation, not the whole online core, to every
    # RT64 consumer so static-link order cannot leave unresolved gate symbols.
    target_sources(
        rt64
        INTERFACE
            "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay/experimental_present_gate.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay/experimental_presentation.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay/experimental_checkpoint_hash.cpp"
    )
    target_include_directories(rt64 INTERFACE "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty")
    if(NOT DKR_ENHANCED_WATER)
        # EnhancedWater.cmake exports src/game to rt64's consumers; the gate
        # sources above include from it whether or not water is built.
        target_include_directories(rt64 INTERFACE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    endif()
endif()
# The standalone frontend below is Windows/Linux only; the launcher itself
# links the owned engines on every desktop target.
if(
    APPLE
    AND DKR_EXPERIMENTAL_RACE_TEST
    AND TARGET DKRPortGame
    AND TARGET DKRExperimentalOwnedGame
    AND DKR_NETPLAY_WEBRTC
)
    target_link_libraries(DKRPortGameCore PRIVATE DKRExperimentalOwnedGame)
endif()
if(TARGET DKRPortGame AND DKR_EXPERIMENTAL_RACE_TEST AND DKR_NETPLAY_WEBRTC AND NOT ANDROID AND NOT APPLE)
    # Opt-in local fixture. Its synthetic directory has no link into the game or packages.
    add_executable(DKRTrophyFixture EXCLUDE_FROM_ALL tests/trophy_fixture.cpp)
    target_compile_features(DKRTrophyFixture PRIVATE cxx_std_20)
    target_include_directories(DKRTrophyFixture PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>")
    target_compile_definitions(DKRTrophyFixture PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,COMPILE_DEFINITIONS>")
    target_compile_options(DKRTrophyFixture PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,COMPILE_OPTIONS>")
    target_link_directories(DKRTrophyFixture PRIVATE "$<TARGET_PROPERTY:DKRPortGame,LINK_DIRECTORIES>")
    target_link_libraries(
        DKRTrophyFixture
        PRIVATE DKRPortGameCore "$<LINK_ONLY:$<TARGET_PROPERTY:DKRPortGameCore,LINK_LIBRARIES>>"
    )
    if(TARGET DKRFilePickerClient)
        target_link_libraries(DKRTrophyFixture PRIVATE DKRFilePickerClient)
    endif()
    if(WIN32)
        set_target_properties(DKRTrophyFixture PROPERTIES WIN32_EXECUTABLE TRUE)
        if(MSVC)
            target_link_options(DKRTrophyFixture PRIVATE /STACK:8388608)
        endif()
    endif()
endif()
if(TARGET DKRPortGame AND DKR_RUNTIME_BUILD_RT64 AND NOT APPLE)
    set(DKR_PRESENTATION_PROBE_SOURCES ${DKR_GAME_SOURCES})
    list(REMOVE_ITEM DKR_PRESENTATION_PROBE_SOURCES src/game/game_main.cpp)
    add_executable(
        DKRExperimentalGpuProbe
        EXCLUDE_FROM_ALL
        tests/experimental_gpu_probe.cpp
        ${DKR_PRESENTATION_PROBE_SOURCES}
        src/game/netplay/experimental_checkpoint_hash.cpp
    )
    target_include_directories(
        DKRExperimentalGpuProbe
        PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>" "${CMAKE_CURRENT_LIST_DIR}/tests/replay_probe"
    )
    target_compile_definitions(
        DKRExperimentalGpuProbe
        PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,COMPILE_DEFINITIONS>" SDL_MAIN_HANDLED=1
    )
    if(DKR_EXPERIMENTAL_RENDER_QUALIFICATION)
        target_compile_definitions(DKRExperimentalGpuProbe PRIVATE DKR_EXPERIMENTAL_RENDER_QUALIFICATION=1)
    endif()
    target_compile_options(DKRExperimentalGpuProbe PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,COMPILE_OPTIONS>")
    target_link_directories(DKRExperimentalGpuProbe PRIVATE "$<TARGET_PROPERTY:DKRPortGame,LINK_DIRECTORIES>")
    target_link_libraries(DKRExperimentalGpuProbe PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,LINK_LIBRARIES>")
    # PRIVATE interactive owner/renderer handoff qualification, never packaged.
    if(
        TARGET DKRExperimentalOwnedGame
        AND DKR_NETPLAY_WEBRTC
        AND (DKR_EXPERIMENTAL_RENDER_QUALIFICATION OR DKR_EXPERIMENTAL_RACE_TEST)
    )
        if(DKR_EXPERIMENTAL_RACE_TEST)
            set(DKR_INTERACTIVE_TARGET DKRExperimentalRaceTest)
            set(DKR_INTERACTIVE_SOURCE src/game/netplay/experimental_race_frontend.cpp)
            set(DKR_PRIVATE_PRESENTATION_SOURCES ${DKR_PRESENTATION_PROBE_SOURCES})
            # Match the late additions to the production presentation sources.
            list(
                APPEND DKR_PRIVATE_PRESENTATION_SOURCES
                src/game/local_model_rt64.cpp
                src/game/mod_store/overlay_images.cpp
            )
            if(TARGET file_to_c)
                list(APPEND DKR_PRIVATE_PRESENTATION_SOURCES "${preview_blob}.c")
            endif()
            add_executable(
                ${DKR_INTERACTIVE_TARGET}
                EXCLUDE_FROM_ALL
                ${DKR_INTERACTIVE_SOURCE}
                ${DKR_PRIVATE_PRESENTATION_SOURCES}
                src/game/netplay/experimental_process.cpp
                src/game/netplay/experimental_present_gate.cpp
            )
            if(TARGET DKRFilePickerClient)
                target_link_libraries(${DKR_INTERACTIVE_TARGET} PRIVATE DKRFilePickerClient)
            endif()
            set_target_properties(
                ${DKR_INTERACTIVE_TARGET}
                PROPERTIES OUTPUT_NAME "DKR-R-RollbackTest" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
            )
            foreach(config Debug Release RelWithDebInfo MinSizeRel)
                string(TOUPPER "${config}" config_upper)
                set_target_properties(
                    ${DKR_INTERACTIVE_TARGET}
                    PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}"
                )
            endforeach()
        else()
            set(DKR_INTERACTIVE_TARGET DKRExperimentalInteractiveProbe)
            set(DKR_INTERACTIVE_SOURCE tests/experimental_interactive_probe.cpp)
            add_executable(
                DKRExperimentalInteractiveProbe
                EXCLUDE_FROM_ALL
                tests/experimental_interactive_probe.cpp
                ${DKR_PRESENTATION_PROBE_SOURCES}
            )
        endif()
        target_include_directories(
            ${DKR_INTERACTIVE_TARGET}
            PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_compile_definitions(
            ${DKR_INTERACTIVE_TARGET}
            PRIVATE
                "$<TARGET_PROPERTY:DKRPortGameCore,COMPILE_DEFINITIONS>"
                SDL_MAIN_HANDLED=1
                DKR_OWNED_TEST_REVISION=${DKR_OWNED_REVISION}
                DKR_OWNED_FULL_SCENES=${DKR_OWNED_FULL_SCENES}
        )
        # The rollback test frontend negotiates the pair of frozen revision
        # contracts, not a hash of the sources that built it.
        string(SHA256 DKR_OWNED_BUILD_ID "v77:${DKR_OWNED_BUILD_ID_V77}|v80:${DKR_OWNED_BUILD_ID_V80}")
        if(DKR_EXPERIMENTAL_RACE_TEST)
            target_link_libraries(DKRPortGameCore PRIVATE DKRExperimentalOwnedGame)
        endif()
        # Only the frontend consumes this manifest. A protocol-identity change
        # must not recompile every unrelated launcher/renderer translation unit.
        set_property(
            SOURCE ${DKR_INTERACTIVE_SOURCE}
            APPEND
            PROPERTY COMPILE_DEFINITIONS DKR_OWNED_BUILD_ID="${DKR_OWNED_BUILD_ID}"
        )
        target_compile_options(${DKR_INTERACTIVE_TARGET} PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,COMPILE_OPTIONS>")
        target_link_directories(${DKR_INTERACTIVE_TARGET} PRIVATE "$<TARGET_PROPERTY:DKRPortGame,LINK_DIRECTORIES>")
        target_link_libraries(
            ${DKR_INTERACTIVE_TARGET}
            PRIVATE DKRExperimentalOwnedGame "$<TARGET_PROPERTY:DKRPortGameCore,LINK_LIBRARIES>"
        )
    endif()
    if(WIN32)
        foreach(
            DKR_PROBE_DLL
            "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
            "${DKR_RT64_SOURCE}/src/contrib/dxc/bin/x64/dxcompiler.dll"
            "${DKR_RT64_SOURCE}/src/contrib/dxc/bin/x64/dxil.dll"
        )
            add_custom_command(
                TARGET DKRExperimentalGpuProbe
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different "${DKR_PROBE_DLL}"
                    "$<TARGET_FILE_DIR:DKRExperimentalGpuProbe>"
                VERBATIM
            )
            if(DKR_INTERACTIVE_TARGET AND TARGET ${DKR_INTERACTIVE_TARGET})
                add_custom_command(
                    TARGET ${DKR_INTERACTIVE_TARGET}
                    POST_BUILD
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different "${DKR_PROBE_DLL}"
                        "$<TARGET_FILE_DIR:${DKR_INTERACTIVE_TARGET}>"
                    VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()

if(DKR_RUNTIME_BUILD_GENERATED)
    # Camera++, the Mod Store HTTP backend and custom vehicles, linked after
    # the owned engines in the order v1.0.11 linked them.
    include(cmake/Camera.cmake)
    target_link_libraries(DKRPortGameCore PRIVATE DKRCameraPresentation)
    if(WIN32)
        target_link_libraries(DKRPortGameCore PRIVATE winhttp crypt32 bcrypt)
    elseif(IOS)
        target_link_libraries(DKRPortGameCore PRIVATE "-framework Foundation")
    elseif(NOT ANDROID)
        find_package(CURL REQUIRED)
        target_link_libraries(DKRPortGameCore PRIVATE CURL::libcurl)
    endif()
    target_link_libraries(DKRPortGameCore PRIVATE DKRCustomVehicles)
    if(UNIX)
        # The online directory's Linux keyring is loaded at run time.
        target_link_libraries(DKRPortGameCore PRIVATE ${CMAKE_DL_LIBS})
    endif()
endif()

if(
    DKR_EXPERIMENTAL_RACE_TEST
    AND NOT TARGET DKRExperimentalRaceTest
    AND NOT (APPLE AND TARGET DKRExperimentalOwnedGame AND DKR_NETPLAY_WEBRTC AND DKR_RUNTIME_BUILD_RT64)
)
    message(
        FATAL_ERROR
        "Experimental race test requires RT64, WebRTC and the reviewed isolated owned Patch Pipeline output"
    )
endif()
target_include_directories(
    DKRRuntimeProbe
    PRIVATE
        "${DKR_RECOMP_SOURCE}/include"
        "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
        "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include"
        "${DKR_MODERN_RUNTIME_SOURCE}/librecomp/include"
)
target_compile_definitions(
    DKRRuntimeProbe
    PRIVATE
        DKR_RUNTIME_GENERATED_FILE_COUNT=${DKR_GENERATED_FILE_COUNT}
        DKR_RUNTIME_HAS_RT64=$<BOOL:${DKR_RUNTIME_BUILD_RT64}>
)
target_link_libraries(DKRRuntimeProbe PRIVATE ultramodern librecomp)
if(DKR_RUNTIME_BUILD_RT64 AND TARGET rt64)
    target_link_libraries(DKRRuntimeProbe PRIVATE rt64)
    if(WIN32)
        # rt64 is static and its SDL dependency is not exported to consumers.
        # Keep the validation probe linkable for aggregate/release builds just
        # like the production game target above.
        target_link_directories(
            DKRRuntimeProbe
            PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
        )
        target_link_libraries(DKRRuntimeProbe PRIVATE SDL2)
    endif()
endif()

set_target_properties(DKRRuntimeProbe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(
        DKRRuntimeProbe
        PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}"
    )
endforeach()

add_executable(DKRRomHash src/rom_hash.cpp)
target_include_directories(DKRRomHash PRIVATE "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty")
set_target_properties(DKRRomHash PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(
        DKRRomHash
        PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/bin/${config}"
    )
endforeach()

if(BUILD_TESTING)
    add_executable(DKRF3DDKRHleExecutionTests tests/f3ddkr_hle_execution_tests.cpp)
    target_compile_features(DKRF3DDKRHleExecutionTests PRIVATE cxx_std_20)
    target_include_directories(DKRF3DDKRHleExecutionTests PRIVATE src/game)
    add_test(NAME DKRF3DDKRHleExecution COMMAND DKRF3DDKRHleExecutionTests)
    add_executable(DKRAndroidPresentationPolicyTests tests/android_presentation_policy_tests.cpp)
    target_compile_features(DKRAndroidPresentationPolicyTests PRIVATE cxx_std_20)
    target_include_directories(DKRAndroidPresentationPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRAndroidPresentationPolicy COMMAND DKRAndroidPresentationPolicyTests)
    if(DKR_RUNTIME_BUILD_RT64 AND NOT ANDROID)
        add_executable(
            DKRAndroidImGuiRotationTests
            tests/android_imgui_rotation_tests.cpp
            "${DKR_RT64_SOURCE}/src/contrib/imgui/imgui.cpp"
            "${DKR_RT64_SOURCE}/src/contrib/imgui/imgui_draw.cpp"
            "${DKR_RT64_SOURCE}/src/contrib/imgui/imgui_tables.cpp"
            "${DKR_RT64_SOURCE}/src/contrib/imgui/imgui_widgets.cpp"
        )
        target_compile_features(DKRAndroidImGuiRotationTests PRIVATE cxx_std_20)
        target_include_directories(
            DKRAndroidImGuiRotationTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_RT64_SOURCE}/src/contrib/imgui"
        )
        add_test(NAME DKRAndroidImGuiRotation COMMAND DKRAndroidImGuiRotationTests)
    endif()
    # Build tooling: dependency patch pipeline, reviewed-ELF digest and the
    # shell entry-point contracts. Needs only git and Python, so it runs in
    # every configuration including the policy-only CI builds.
    if(DKR_NETPLAY_WEBRTC)
        add_executable(DKRPicoHashCallbackTests tests/picohash_callback_tests.c)
        target_include_directories(DKRPicoHashCallbackTests PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/libjuice/src")
        add_test(NAME DKRPicoHashCallbacks COMMAND DKRPicoHashCallbackTests)
    endif()

    # The Python integration test links this harness with generated guest code.
    # Compile it here too so every host build and clang-tidy can check it.
    add_library(DKRCustomBossFinishHarness OBJECT tests/custom_boss_finish_harness.c)
    target_compile_features(DKRCustomBossFinishHarness PRIVATE c_std_11)
    target_include_directories(DKRCustomBossFinishHarness PRIVATE "${DKR_RECOMP_SOURCE}/include")

    foreach(
        tooling_test
        IN
        ITEMS
            "DKRBuildTooling|build_tooling_tests.py"
            "DKRHostTaskPolicy|host_task_policy_tests.py"
            "DKRLegacyModPipeline|legacy_mod_pipeline_tests.py"
            "DKRToolingUtilities|tooling_utilities_tests.py"
            "DKRSourcePackaging|source_packaging_tests.py"
            "DKRBuildIteration|build_iteration_tests.py"
            "DKRCustomBossFinish|custom_boss_finish_tests.py"
            "DKRDeveloperEntrypoints|developer_entrypoint_tests.py"
            "DKRAssetScan|asset_scan_tests.py"
            "DKRRegressionHarness|regression_harness_tests.py"
            "DKRHarnessReports|harness_report_tests.py"
            "DKRReplayCapture|replay_capture_tests.py"
            "DKRCiSummary|ci_summary_tests.py"
            "DKRStressRunner|stress_runner_tests.py"
            "DKROwnedContentIdentity|owned_content_identity_tests.py"
            "DKRPatternGuard|pattern_guard_tests.py"
            "DKRAgentHooks|agent_hooks_tests.py"
            "DKRLauncherCopySource|launcher_copy_source_tests.py"
    )
        string(REPLACE "|" ";" tooling_test "${tooling_test}")
        list(GET tooling_test 0 test_name)
        list(GET tooling_test 1 test_script)
        add_test(NAME ${test_name} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/${test_script}")
        set_tests_properties(${test_name} PROPERTIES LABELS "host;tooling" TIMEOUT 180)
    endforeach()
    if(UNIX)
        add_test(
            NAME DKRIosPackaging
            COMMAND "${Python3_EXECUTABLE}" "${DKRPORT_ROOT}/scripts/tests/test_package_ios.py"
        )
        set_tests_properties(DKRIosPackaging PROPERTIES LABELS "host;tooling" TIMEOUT 180)
    endif()
    if(Python3_Interpreter_FOUND)
        add_test(
            NAME DKRStartupFlowPipeline
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/tests/test_startup_flow_pipeline.py"
        )
        add_test(
            NAME DKRTrackSelectDrawPipeline
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/tests/test_track_select_draw_pipeline.py"
        )
    endif()
    if(APPLE)
        # Compiled directly so the policy-only CI configuration, which has no
        # DKRLegacyModProcess target, still runs the sandbox regression test.
        add_executable(DKRLegacyModSandboxTests tests/legacy_mod_sandbox_tests.cpp src/game/mods/legacy_mod_process.cpp)
        target_include_directories(DKRLegacyModSandboxTests PRIVATE src/game/mods)
        target_compile_features(DKRLegacyModSandboxTests PRIVATE cxx_std_20)
        add_test(NAME DKRLegacyModSandbox COMMAND DKRLegacyModSandboxTests)
    endif()
    add_executable(DKRRenderIdlePolicyTests tests/render_idle_policy_tests.cpp)
    add_executable(DKRTrackSelectDrawTests tests/track_select_draw_tests.cpp)
    target_compile_features(DKRTrackSelectDrawTests PRIVATE cxx_std_20)
    target_include_directories(
        DKRTrackSelectDrawTests
        PRIVATE src/game "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
    )
    add_test(NAME DKRTrackSelectDraw COMMAND DKRTrackSelectDrawTests)
    add_executable(DKRRenderPassPolicyTests tests/render_pass_policy_tests.cpp)
    target_compile_features(DKRRenderPassPolicyTests PRIVATE cxx_std_20)
    add_test(NAME DKRRenderPassPolicy COMMAND DKRRenderPassPolicyTests)
    set_tests_properties(DKRRenderPassPolicy PROPERTIES ENVIRONMENT "DKR_POWER_PROFILE=1")
    target_compile_features(DKRRenderIdlePolicyTests PRIVATE cxx_std_20)
    target_link_libraries(DKRRenderIdlePolicyTests PRIVATE Threads::Threads)
    add_test(NAME DKRRenderIdlePolicy COMMAND DKRRenderIdlePolicyTests)
    set_tests_properties(DKRRenderIdlePolicy PROPERTIES TIMEOUT 15)
    add_executable(DKRHostTaskLifetimeTests tests/host_task_lifetime_tests.cpp)
    target_compile_features(DKRHostTaskLifetimeTests PRIVATE cxx_std_20)
    target_link_libraries(DKRHostTaskLifetimeTests PRIVATE Threads::Threads)
    add_test(NAME DKRHostTaskLifetime COMMAND DKRHostTaskLifetimeTests)
    add_executable(DKRPerformancePolicyTests tests/performance_policy_tests.cpp)
    add_test(NAME DKRPerformancePolicy COMMAND DKRPerformancePolicyTests)
    set_tests_properties(DKRPerformancePolicy PROPERTIES ENVIRONMENT "DKR_POWER_PROFILE=1")
    if(DKR_RUNTIME_BUILD_RT64)
        # Explicit microbenchmarks, not pass/fail performance claims. Never run
        # during other builds or tests; driver/game qualification is separate.
        foreach(variant IN ITEMS Baseline Candidate)
            set(timer_source "${CMAKE_BINARY_DIR}/generated/performance-pacing/src/common/rt64_timer.cpp")
            add_executable(
                DKROptimisationBench${variant}
                EXCLUDE_FROM_ALL
                tests/optimisation_microbench.cpp
                "${timer_source}"
            )
            if(variant STREQUAL "Baseline")
                target_compile_definitions(DKROptimisationBench${variant} PRIVATE DKR_PRESENTATION_LEGACY_WAIT=1)
            endif()
            target_include_directories(
                DKROptimisationBench${variant}
                PRIVATE "${DKR_RT64_SOURCE}/src" "${DKR_RT64_SOURCE}/src/common" "${CMAKE_CURRENT_LIST_DIR}/src/game"
            )
            if(WIN32)
                target_link_libraries(DKROptimisationBench${variant} PRIVATE winmm)
            endif()
        endforeach()
    endif()
    add_executable(DKRMobileTouchPolicyTests tests/mobile_touch_policy_tests.cpp)
    target_compile_features(DKRMobileTouchPolicyTests PRIVATE cxx_std_20)
    add_test(NAME DKRMobileTouchPolicy COMMAND DKRMobileTouchPolicyTests)
    if(DKR_RUNTIME_BUILD_RT64 AND NOT ANDROID)
        add_executable(DKRMobileUiTests tests/mobile_ui_tests.cpp src/android/mobile_ui.cpp)
        target_compile_features(DKRMobileUiTests PRIVATE cxx_std_20)
        target_compile_definitions(DKRMobileUiTests PRIVATE DKR_MOBILE_UI_TEST=1 SDL_MAIN_HANDLED=1)
        target_include_directories(DKRMobileUiTests PRIVATE "${DKR_RT64_SOURCE}/src/contrib" "${DKR_RT64_SOURCE}/src")
        target_link_libraries(DKRMobileUiTests PRIVATE rt64)
        if(WIN32)
            target_include_directories(
                DKRMobileUiTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/include"
            )
            target_link_directories(
                DKRMobileUiTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRMobileUiTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRMobileUiTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRMobileUiTests>/SDL2.dll"
            )
        else()
            target_include_directories(DKRMobileUiTests PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(DKRMobileUiTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRMobileUi COMMAND DKRMobileUiTests)
        add_executable(DKRIosEventQueueTests tests/ios_event_queue_tests.cpp)
        target_compile_features(DKRIosEventQueueTests PRIVATE cxx_std_20)
        target_compile_definitions(DKRIosEventQueueTests PRIVATE SDL_MAIN_HANDLED=1)
        if(WIN32)
            target_include_directories(
                DKRIosEventQueueTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/include"
            )
        else()
            target_include_directories(DKRIosEventQueueTests PRIVATE ${SDL2_INCLUDE_DIRS})
        endif()
        add_test(NAME DKRIosEventQueue COMMAND DKRIosEventQueueTests)
    endif()
    add_executable(DKRMobileGraphicsPresetTests tests/mobile_graphics_preset_tests.cpp)
    target_include_directories(
        DKRMobileGraphicsPresetTests
        PRIVATE "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include" "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
    )
    add_test(NAME DKRMobileGraphicsPreset COMMAND DKRMobileGraphicsPresetTests)
    add_executable(DKRAndroidStorageTests tests/android_storage_tests.cpp)
    add_executable(DKRAndroidCompatibilityTests tests/android_compatibility_tests.cpp)
    target_compile_features(DKRAndroidCompatibilityTests PRIVATE cxx_std_20)
    add_test(NAME DKRAndroidCompatibility COMMAND DKRAndroidCompatibilityTests)
    if(DKR_RUNTIME_BUILD_RT64)
        add_executable(DKRAndroidTextureCopyTests tests/android_texture_copy_tests.cpp)
        target_include_directories(DKRAndroidTextureCopyTests PRIVATE "${DKR_RT64_SOURCE}/src/contrib/plume")
        target_compile_definitions(DKRAndroidTextureCopyTests PRIVATE NOMINMAX)
        add_test(NAME DKRAndroidTextureCopy COMMAND DKRAndroidTextureCopyTests)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        add_test(
            NAME DKRAndroidStartupContract
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/android_startup_contract_tests.py"
        )
        # Explicit GPU check: exercise the actual remaining Android startup
        # helper on desktop Vulkan, not a separate simplified implementation.
        add_executable(DKRAndroidTransferGpuTests EXCLUDE_FROM_ALL tests/android_transfer_gpu_tests.cpp)
        target_compile_features(DKRAndroidTransferGpuTests PRIVATE cxx_std_20)
        # This buffer-only renderer probe also configures without generated ROM
        # payloads. Consume renderer headers directly; no game target is needed.
        target_include_directories(
            DKRAndroidTransferGpuTests
            PRIVATE
                "${DKR_RT64_SOURCE}/src"
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
                "$<TARGET_PROPERTY:rt64,INCLUDE_DIRECTORIES>"
        )
        target_compile_definitions(DKRAndroidTransferGpuTests PRIVATE DKR_GRAPHICS_FAULT_TEST=1 NOMINMAX)
        target_link_libraries(DKRAndroidTransferGpuTests PRIVATE rt64)
        if(WIN32)
            target_link_directories(
                DKRAndroidTransferGpuTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRAndroidTransferGpuTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRAndroidTransferGpuTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRAndroidTransferGpuTests>/SDL2.dll"
            )
        else()
            target_link_libraries(DKRAndroidTransferGpuTests PRIVATE ${SDL2_LIBRARIES})
        endif()
    endif()
    add_executable(DKRGraphicsResourceFailureTests tests/graphics_resource_failure_tests.cpp)
    add_executable(DKRAndroidPipelineCacheTests tests/android_pipeline_cache_tests.cpp)
    target_compile_features(DKRAndroidPipelineCacheTests PRIVATE cxx_std_20)
    add_test(NAME DKRAndroidPipelineCache COMMAND DKRAndroidPipelineCacheTests)
    if(TARGET rt64)
        add_executable(
            DKRAndroidRenderPassGpuTests
            EXCLUDE_FROM_ALL
            tests/android_render_pass_gpu_tests.cpp
            "${DKR_RT64_SOURCE}/src/contrib/plume/plume_vulkan.cpp"
            "${DKR_RT64_SOURCE}/src/contrib/plume/plume_vulkan.h"
        )
        dkr_stage_patch(
            DKRAndroidRenderPassGpuTests
            "${DKR_RT64_SOURCE}"
            test-android-pass-retention
            "${DKRPORT_ROOT}/patches/android/vulkan-pass-retention.patch"
            src/contrib/plume/plume_vulkan.cpp
        )
        configure_file(
            "${DKR_RT64_SOURCE}/src/contrib/plume/plume_vulkan.h"
            "${CMAKE_BINARY_DIR}/generated/test-android-pass-retention/src/contrib/plume/plume_vulkan.h"
            COPYONLY
        )
        dkr_stage_patch(
            DKRAndroidRenderPassGpuTests
            "${CMAKE_BINARY_DIR}/generated/test-android-pass-retention"
            test-android-read-barriers
            "${DKRPORT_ROOT}/patches/android/vulkan-read-barriers.patch"
            src/contrib/plume/plume_vulkan.cpp
            src/contrib/plume/plume_vulkan.h
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/test-android-read-barriers/src/contrib/plume/plume_vulkan.cpp"
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/contrib/plume;${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        target_include_directories(
            DKRAndroidRenderPassGpuTests
            BEFORE
            PRIVATE "${CMAKE_BINARY_DIR}/generated/test-android-read-barriers/src/contrib/plume"
        )
        target_compile_features(DKRAndroidRenderPassGpuTests PRIVATE cxx_std_20)
        target_compile_definitions(DKRAndroidRenderPassGpuTests PRIVATE NOMINMAX)
        target_include_directories(DKRAndroidRenderPassGpuTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
        target_link_libraries(DKRAndroidRenderPassGpuTests PRIVATE plume)
        if(PLUME_SDL_VULKAN_ENABLED)
            target_link_libraries(DKRAndroidRenderPassGpuTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_executable(
            DKRAndroidUploadGpuTests
            EXCLUDE_FROM_ALL
            tests/android_upload_gpu_tests.cpp
            "${DKR_RT64_SOURCE}/src/render/rt64_buffer_uploader.cpp"
        )
        dkr_stage_patch(
            DKRAndroidUploadGpuTests
            "${DKR_RT64_SOURCE}"
            test-android-buffer-lifecycle
            "${DKRPORT_ROOT}/patches/android/buffer-worker-lifecycle.patch"
            src/render/rt64_buffer_uploader.cpp
        )
        dkr_stage_patch(
            DKRAndroidUploadGpuTests
            "${CMAKE_BINARY_DIR}/generated/test-android-buffer-lifecycle"
            test-android-small-upload
            "${DKRPORT_ROOT}/patches/android/buffer-small-upload.patch"
            src/render/rt64_buffer_uploader.cpp
        )
        set_source_files_properties(
            "${CMAKE_BINARY_DIR}/generated/test-android-small-upload/src/render/rt64_buffer_uploader.cpp"
            PROPERTIES INCLUDE_DIRECTORIES "${DKR_RT64_SOURCE}/src/render;${DKRPORT_ROOT}/runtime-recomp/src/game"
        )
        target_compile_features(DKRAndroidUploadGpuTests PRIVATE cxx_std_20)
        target_compile_definitions(DKRAndroidUploadGpuTests PRIVATE NOMINMAX)
        target_include_directories(
            DKRAndroidUploadGpuTests
            PRIVATE
                "${DKR_RT64_SOURCE}/src"
                "${DKR_RT64_SOURCE}/src/contrib/plume"
                "${DKRPORT_ROOT}/runtime-recomp/src/game"
        )
        target_link_libraries(DKRAndroidUploadGpuTests PRIVATE rt64)
        # Reference path for controlled upload microbenchmarks, never packaged.
        add_executable(
            DKRAndroidUploadBaselineTests
            EXCLUDE_FROM_ALL
            tests/android_upload_gpu_tests.cpp
            "${DKR_RT64_SOURCE}/src/render/rt64_buffer_uploader.cpp"
        )
        dkr_stage_patch(
            DKRAndroidUploadBaselineTests
            "${DKR_RT64_SOURCE}"
            test-android-upload-baseline
            "${DKRPORT_ROOT}/patches/android/buffer-worker-lifecycle.patch"
            src/render/rt64_buffer_uploader.cpp
        )
        target_compile_features(DKRAndroidUploadBaselineTests PRIVATE cxx_std_20)
        target_compile_definitions(DKRAndroidUploadBaselineTests PRIVATE NOMINMAX)
        target_include_directories(
            DKRAndroidUploadBaselineTests
            PRIVATE "${DKR_RT64_SOURCE}/src" "${DKR_RT64_SOURCE}/src/contrib/plume"
        )
        target_link_libraries(DKRAndroidUploadBaselineTests PRIVATE rt64)
        if(WIN32)
            target_link_directories(
                DKRAndroidUploadBaselineTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRAndroidUploadBaselineTests PRIVATE SDL2)
            target_link_directories(
                DKRAndroidUploadGpuTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRAndroidUploadGpuTests PRIVATE SDL2)
        else()
            target_link_libraries(DKRAndroidUploadBaselineTests PRIVATE ${SDL2_LIBRARIES})
            target_link_libraries(DKRAndroidUploadGpuTests PRIVATE ${SDL2_LIBRARIES})
        endif()
    endif()
    target_compile_features(DKRGraphicsResourceFailureTests PRIVATE cxx_std_20)
    target_compile_definitions(DKRGraphicsResourceFailureTests PRIVATE DKR_GRAPHICS_FAULT_TEST=1)
    add_test(NAME DKRGraphicsResourceFailure COMMAND DKRGraphicsResourceFailureTests)
    set_tests_properties(DKRGraphicsResourceFailure PROPERTIES TIMEOUT 5)
    target_compile_features(DKRAndroidStorageTests PRIVATE cxx_std_20)
    add_test(NAME DKRAndroidStorage COMMAND DKRAndroidStorageTests)
    foreach(snapshot_variant IN ITEMS Native AndroidCompatibility)
        add_executable(DKRAtomicSnapshot${snapshot_variant}Tests tests/atomic_snapshot_tests.cpp)
        target_include_directories(
            DKRAtomicSnapshot${snapshot_variant}Tests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        target_compile_features(DKRAtomicSnapshot${snapshot_variant}Tests PRIVATE cxx_std_20)
        if(snapshot_variant STREQUAL "AndroidCompatibility")
            target_compile_definitions(
                DKRAtomicSnapshot${snapshot_variant}Tests
                PRIVATE DKR_TEST_ATOMIC_SNAPSHOT_FALLBACK=1
            )
        endif()
        add_test(NAME DKRAtomicSnapshot${snapshot_variant} COMMAND DKRAtomicSnapshot${snapshot_variant}Tests)
    endforeach()
    if(DKR_RUNTIME_BUILD_RT64 AND DKR_RUNTIME_BUILD_SDL3_INPUT_HOST)
        add_executable(
            DKRSdl3InputClientTests
            tests/sdl3_input_client_tests.cpp
            src/game/controller_feedback/input_client.cpp
        )
        target_include_directories(DKRSdl3InputClientTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
        target_compile_definitions(DKRSdl3InputClientTests PRIVATE NOMINMAX)
        if(WIN32)
            target_link_libraries(DKRSdl3InputClientTests PRIVATE ws2_32)
        endif()
        add_dependencies(DKRSdl3InputClientTests DKRSdl3InputHost)
        add_test(
            NAME DKRSdl3InputClient
            COMMAND
                DKRSdl3InputClientTests "$<TARGET_FILE:DKRSdl3InputHost>"
                "${CMAKE_CURRENT_LIST_DIR}/../assets/controllers/gamecontrollerdb.txt"
        )
        add_test(
            NAME DKRSdl3InputHostSelfTest
            COMMAND
                DKRSdl3InputHost --self-test --mappings
                "${CMAKE_CURRENT_LIST_DIR}/../assets/controllers/gamecontrollerdb.txt"
        )
    endif()

    add_executable(DKRNetplayCoreTests tests/netplay_core_tests.cpp)
    target_link_libraries(DKRNetplayCoreTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRNetplayCore COMMAND DKRNetplayCoreTests)

    add_executable(DKRNetplayManifestBuilderTests tests/netplay_manifest_builder_tests.cpp)
    target_include_directories(DKRNetplayManifestBuilderTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_link_libraries(DKRNetplayManifestBuilderTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRNetplayManifestBuilder COMMAND DKRNetplayManifestBuilderTests)

    add_executable(DKRSignalSafeTextTests tests/signal_safe_text_tests.cpp)
    target_include_directories(DKRSignalSafeTextTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRSignalSafeText COMMAND DKRSignalSafeTextTests)

    add_executable(DKRExperimentalConfirmedOutputTests tests/experimental_confirmed_output_tests.cpp)
    find_package(Threads REQUIRED)
    target_link_libraries(DKRExperimentalConfirmedOutputTests PRIVATE DKRNetplayCore Threads::Threads)
    add_test(NAME DKRExperimentalConfirmedOutput COMMAND DKRExperimentalConfirmedOutputTests)
    set_tests_properties(DKRExperimentalConfirmedOutput PROPERTIES TIMEOUT 30)

    add_executable(DKRQuickJoinTransportTests tests/quick_join_transport_tests.cpp)
    target_link_libraries(DKRQuickJoinTransportTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRQuickJoinTransport COMMAND DKRQuickJoinTransportTests)

    add_executable(DKRAuthoritativeStateCodecTests tests/authoritative_state_codec_tests.cpp)
    target_link_libraries(DKRAuthoritativeStateCodecTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRAuthoritativeStateCodec COMMAND DKRAuthoritativeStateCodecTests)

    add_executable(DKRRuntimeStateTests tests/runtime_state_tests.cpp)
    target_include_directories(
        DKRRuntimeStateTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game/netplay" "${DKR_RECOMP_SOURCE}/include"
    )
    target_link_libraries(DKRRuntimeStateTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRRuntimeState COMMAND DKRRuntimeStateTests)

    add_executable(DKROnlineWaitStateTests tests/online_wait_state_tests.cpp)
    target_include_directories(DKROnlineWaitStateTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKROnlineWaitState COMMAND DKROnlineWaitStateTests)

    add_executable(DKRRollbackStateStoreTests tests/rollback_state_store_tests.cpp)
    target_link_libraries(DKRRollbackStateStoreTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRRollbackStateStore COMMAND DKRRollbackStateStoreTests)

    foreach(DKR_TEST_REVISION IN ITEMS 77 80)
        add_executable(
            DKRRollbackSimulationState${DKR_TEST_REVISION}Tests
            tests/rollback_simulation_state_tests.cpp
            src/game/netplay/authoritative_state.cpp
            src/game/netplay/rollback_simulation_state.cpp
        )
        target_include_directories(
            DKRRollbackSimulationState${DKR_TEST_REVISION}Tests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        target_compile_definitions(
            DKRRollbackSimulationState${DKR_TEST_REVISION}Tests
            PRIVATE DKR_TEST_REVISION=${DKR_TEST_REVISION}
        )
        add_test(
            NAME DKRRollbackSimulationState${DKR_TEST_REVISION}
            COMMAND DKRRollbackSimulationState${DKR_TEST_REVISION}Tests
        )
    endforeach()

    add_executable(DKRRollbackDriverTests tests/rollback_driver_tests.cpp)
    target_link_libraries(DKRRollbackDriverTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRRollbackDriver COMMAND DKRRollbackDriverTests)

    add_executable(DKRExperimentalRollbackTests tests/experimental_rollback_tests.cpp)
    target_link_libraries(DKRExperimentalRollbackTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalRollback COMMAND DKRExperimentalRollbackTests)
    add_executable(DKRLocalSceneryTests tests/local_scenery_tests.cpp)
    target_link_libraries(DKRLocalSceneryTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRLocalScenery COMMAND DKRLocalSceneryTests)
    if(DKR_EXPERIMENTAL_OWNED_GENERATED)
        add_executable(
            DKRCheckedMemoryTests
            tests/replay_probe/checked_memory_tests.cpp
            tests/replay_probe/probe_bridge.c
        )
        target_include_directories(
            DKRCheckedMemoryTests
            BEFORE
            PRIVATE "${DKR_EXPERIMENTAL_OWNED_GENERATED}" tests/replay_probe src/game
        )
        target_compile_features(DKRCheckedMemoryTests PRIVATE c_std_11 cxx_std_20)
        if(MSVC)
            target_compile_options(DKRCheckedMemoryTests PRIVATE /fp:strict)
        else()
            target_compile_options(DKRCheckedMemoryTests PRIVATE -fno-strict-aliasing)
            target_link_libraries(DKRCheckedMemoryTests PRIVATE m)
        endif()
        add_test(NAME DKRCheckedMemory COMMAND DKRCheckedMemoryTests)
    endif()
    add_executable(
        DKRPresentationOwnershipTests
        tests/experimental_presentation_tests.cpp
        src/game/renderer_snapshot.cpp
    )
    target_link_libraries(DKRPresentationOwnershipTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRPresentationOwnership COMMAND DKRPresentationOwnershipTests)
    add_executable(DKRExperimentalOwnerInputTests tests/experimental_owner_input_tests.cpp)
    target_link_libraries(DKRExperimentalOwnerInputTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalOwnerInput COMMAND DKRExperimentalOwnerInputTests)
    add_executable(DKRExperimentalTimelineTests tests/experimental_timeline_tests.cpp)
    target_link_libraries(DKRExperimentalTimelineTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalTimeline COMMAND DKRExperimentalTimelineTests)
    add_executable(DKRExperimentalEpochTests tests/experimental_epoch_tests.cpp)
    target_link_libraries(DKRExperimentalEpochTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalEpoch COMMAND DKRExperimentalEpochTests)
    add_executable(DKRExperimentalSessionTests tests/experimental_session_tests.cpp)
    target_link_libraries(DKRExperimentalSessionTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalSession COMMAND DKRExperimentalSessionTests)
    add_executable(DKRExperimentalNetworkTests tests/experimental_network_tests.cpp)
    # experimental_network.cpp carries SDK 2 tool packets (sdk2_bridge.cpp in
    # DKRCustomMagicCodes); the game resolves them at its own link.
    target_link_libraries(DKRExperimentalNetworkTests PRIVATE DKRNetplayCore DKRCustomMagicCodes)
    add_test(NAME DKRExperimentalNetwork COMMAND DKRExperimentalNetworkTests)
    add_executable(DKRProbeMemoryInlineTests tests/probe_memory_inline_tests.c tests/replay_probe/probe_bridge.c)
    target_include_directories(DKRProbeMemoryInlineTests PRIVATE src/game)
    if(NOT MSVC)
        target_link_libraries(DKRProbeMemoryInlineTests PRIVATE m)
    endif()
    add_test(NAME DKRProbeMemoryInline COMMAND DKRProbeMemoryInlineTests)
    add_executable(DKRExperimentalLaunchTests tests/experimental_launch_tests.cpp)
    target_link_libraries(DKRExperimentalLaunchTests PRIVATE DKRNetplayCore)
    add_executable(DKRExperimentalLobbyAdmissionTests tests/experimental_lobby_admission_tests.cpp)
    target_link_libraries(DKRExperimentalLobbyAdmissionTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalLobbyAdmission COMMAND DKRExperimentalLobbyAdmissionTests)
    add_test(NAME DKRExperimentalLaunch COMMAND DKRExperimentalLaunchTests)
    add_executable(DKRExperimentalPcmTests tests/experimental_pcm_tests.cpp)
    target_link_libraries(DKRExperimentalPcmTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalPcm COMMAND DKRExperimentalPcmTests)
    if(WIN32 OR (UNIX AND NOT ANDROID AND NOT APPLE))
        add_executable(
            DKRExperimentalProcessTests
            tests/experimental_process_tests.cpp
            src/game/netplay/experimental_process.cpp
        )
        target_include_directories(DKRExperimentalProcessTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
        add_test(NAME DKRExperimentalProcess COMMAND DKRExperimentalProcessTests)
        set_tests_properties(DKRExperimentalProcess PROPERTIES TIMEOUT 15)
    endif()
    set_tests_properties(DKRExperimentalNetwork PROPERTIES TIMEOUT 60)
    add_executable(DKRExperimentalCheckpointHashTests tests/experimental_checkpoint_hash_tests.cpp)
    target_link_libraries(DKRExperimentalCheckpointHashTests PRIVATE DKRNetplayCore)
    target_include_directories(DKRExperimentalCheckpointHashTests PRIVATE "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty")
    add_test(NAME DKRExperimentalCheckpointHash COMMAND DKRExperimentalCheckpointHashTests)
    set_tests_properties(DKRExperimentalSession PROPERTIES TIMEOUT 60)
    add_executable(DKRExperimentalEepromTests tests/experimental_eeprom_tests.cpp)
    target_link_libraries(DKRExperimentalEepromTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRExperimentalEeprom COMMAND DKRExperimentalEepromTests)

    add_executable(DKRSecureChannelTests tests/secure_channel_tests.cpp)
    target_link_libraries(DKRSecureChannelTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRSecureChannel COMMAND DKRSecureChannelTests)

    add_executable(DKRFriendServiceTests tests/friend_service_tests.cpp)
    target_link_libraries(DKRFriendServiceTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRFriendService COMMAND DKRFriendServiceTests)
    if(DKR_NETPLAY_WEBRTC)
        add_executable(DKRFriendDeliveryTests tests/friend_delivery_tests.cpp)
        target_link_libraries(DKRFriendDeliveryTests PRIVATE DKRNetplayCore)
        target_include_directories(DKRFriendDeliveryTests PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include")
        add_test(NAME DKRFriendDelivery COMMAND DKRFriendDeliveryTests)
        set_tests_properties(DKRFriendDelivery PROPERTIES TIMEOUT 20)
        add_test(NAME DKRFriendLocalIntegration COMMAND DKRFriendDeliveryTests --integration)
        set_tests_properties(DKRFriendLocalIntegration PROPERTIES TIMEOUT 150)
        add_executable(DKRQuickJoinLifecycleTests tests/quick_join_lifecycle_tests.cpp)
        target_link_libraries(DKRQuickJoinLifecycleTests PRIVATE DKRNetplayCore)
        target_include_directories(DKRQuickJoinLifecycleTests PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include")
        add_test(NAME DKRQuickJoinLifecycle COMMAND DKRQuickJoinLifecycleTests)
        set_tests_properties(DKRQuickJoinLifecycle PROPERTIES TIMEOUT 90)
        # DKRNetplayCore reaches the online mod profile, whose Game Pak matching
        # calls rom::inspect. Nothing here needs it at run time, but a linker
        # that takes that archive member has to resolve it, so the revision
        # reader comes along as in the other tests that link the profile.
        add_executable(
            DKRExperimentalQuickJoinTests
            tests/experimental_network_tests.cpp
            src/game/rom_revision.cpp
            src/game/startup_performance.cpp
        )
        target_link_libraries(DKRExperimentalQuickJoinTests PRIVATE DKRNetplayCore DKRCustomMagicCodes)
        target_include_directories(
            DKRExperimentalQuickJoinTests
            PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include" "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
        )
        target_compile_definitions(DKRExperimentalQuickJoinTests PRIVATE DKR_EXPERIMENTAL_QUICKJOIN_TEST=1)
        add_test(NAME DKRExperimentalQuickJoin COMMAND DKRExperimentalQuickJoinTests)
        set_tests_properties(DKRExperimentalQuickJoin PROPERTIES TIMEOUT 90)
    endif()

    add_executable(DKRDatagramSocketTests tests/datagram_socket_tests.cpp)
    target_link_libraries(DKRDatagramSocketTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRDatagramSocket COMMAND DKRDatagramSocketTests)

    add_executable(DKRDirectSessionTests tests/direct_session_tests.cpp)
    target_link_libraries(DKRDirectSessionTests PRIVATE DKRNetplayCore)
    if(MSVC)
        # This single harness nests many complete multi-peer fixtures. Keep its
        # Windows test stack comparable to Linux; do not change the game stack.
        target_link_options(DKRDirectSessionTests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME DKRDirectSession COMMAND DKRDirectSessionTests)
    add_executable(DKROnlineModAdmissionTests tests/online_mod_admission_tests.cpp)
    target_link_libraries(DKROnlineModAdmissionTests PRIVATE DKRNetplayCore)
    add_test(NAME DKROnlineModAdmission COMMAND DKROnlineModAdmissionTests)
    add_executable(DKRNetplayInputLatencyTests tests/netplay_input_latency_tests.cpp)
    target_link_libraries(DKRNetplayInputLatencyTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRNetplayInputLatency COMMAND DKRNetplayInputLatencyTests)
    add_executable(DKRLegacyMemorySafetyTests tests/legacy_memory_safety_tests.cpp)
    dkr_guest_symbols(DKRLegacyMemorySafetyTests)
    add_test(NAME DKRLegacyMemorySafety COMMAND DKRLegacyMemorySafetyTests)
    # fixtures-v<rev>/: the production policy's N64Recomp output, one function
    # per file (scripts/compose_payloads.py). cmake/PreparedInputs.cmake
    # defaults this to the prepared directory when it has them.
    set(DKR_MEMORY_FIXTURE_ROOT
        ""
        CACHE PATH
        "Fresh one-function-per-file Patch Pipeline fixtures for headless crash regression"
    )
    if(DKR_MEMORY_FIXTURE_ROOT)
        foreach(revision IN ITEMS 77 80)
            # One-function-per-file output doesn't include the payload's
            # declarations; force the fixture directory's funcs.h into it.
            set(guest_fixture_funcs "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/funcs.h")
            if(MSVC)
                set(guest_fixture_include "$<$<COMPILE_LANGUAGE:C>:/FI${guest_fixture_funcs}>")
            else()
                set(guest_fixture_include "$<$<COMPILE_LANGUAGE:C>:SHELL:-include ${guest_fixture_funcs}>")
            endif()
            set(memory_guest_sources "tests/legacy_memory_guest_tests.cpp")
            foreach(
                fn
                IN
                ITEMS
                    mempool_init_main
                    mempool_init
                    mempool_alloc
                    mempool_alloc_safe
                    mempool_slot_find
                    mempool_slot_assign
                    mempool_slot_clear
                    mempool_get_pool
                    mempool_free
                    mempool_free_addr
                    mempool_free_queue
                    mempool_free_queue_clear
                    mempool_free_timer
                    transition_begin
                    transition_end
                    transition_update
                    transition_fullscreen_start
                    transition_init_shape
                    transition_init_circle
                    transition_init_blank
                    transition_update_fullscreen
                    transition_update_shape
                    transition_update_circle
                    transition_update_blank
            )
                list(APPEND memory_guest_sources "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/${fn}.c")
            endforeach()
            add_executable(DKRLegacyMemoryGuest${revision}Tests ${memory_guest_sources})
            dkr_guest_symbols(DKRLegacyMemoryGuest${revision}Tests)
            target_compile_definitions(
                DKRLegacyMemoryGuest${revision}Tests
                PRIVATE DKR_MEMORY_TEST_REVISION=${revision}
            )
            target_include_directories(
                DKRLegacyMemoryGuest${revision}Tests
                PRIVATE
                    "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}"
                    "${DKR_DEPENDENCIES_DIR}/n64-modern-runtime/N64Recomp/include"
            )
            if(NOT MSVC)
                target_compile_options(DKRLegacyMemoryGuest${revision}Tests PRIVATE -Wno-implicit-function-declaration)
                target_link_libraries(DKRLegacyMemoryGuest${revision}Tests PRIVATE m)
            endif()
            add_test(NAME DKRLegacyMemoryGuest${revision} COMMAND DKRLegacyMemoryGuest${revision}Tests)
            # The memory stability release gate: the production allocator with
            # and without the primary heap admission (primary_heap.h).
            set(memory_stability_sources tests/memory_stability_tests.cpp src/game/netplay/runtime_state.cpp)
            foreach(
                fn
                IN
                ITEMS
                    mempool_init_main
                    mempool_init
                    mempool_alloc
                    mempool_alloc_safe
                    mempool_slot_find
                    mempool_slot_assign
                    mempool_slot_clear
                    mempool_get_pool
                    mempool_free
                    mempool_free_addr
                    mempool_free_queue
                    mempool_free_queue_clear
                    mempool_free_timer
            )
                list(APPEND memory_stability_sources "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/${fn}.c")
            endforeach()
            add_executable(DKRMemoryStability${revision}Tests ${memory_stability_sources})
            dkr_guest_symbols(DKRMemoryStability${revision}Tests)
            target_compile_features(DKRMemoryStability${revision}Tests PRIVATE cxx_std_20)
            target_compile_definitions(DKRMemoryStability${revision}Tests PRIVATE DKR_MEMORY_TEST_REVISION=${revision})
            target_include_directories(
                DKRMemoryStability${revision}Tests
                PRIVATE
                    src/game
                    "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}"
                    "${DKR_DEPENDENCIES_DIR}/n64-modern-runtime/N64Recomp/include"
            )
            target_compile_options(DKRMemoryStability${revision}Tests PRIVATE "${guest_fixture_include}")
            if(MSVC)
                # The Before phase deliberately throws through the guest C code.
                target_compile_options(
                    DKRMemoryStability${revision}Tests
                    PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/EHsc>" "$<$<COMPILE_LANGUAGE:CXX>:/EHc->"
                )
            else()
                target_link_libraries(DKRMemoryStability${revision}Tests PRIVATE m)
            endif()
            add_test(NAME DKRMemoryStability${revision}Checks COMMAND DKRMemoryStability${revision}Tests)
            set_tests_properties(DKRMemoryStability${revision}Checks PROPERTIES LABELS "host;runtime" TIMEOUT 120)
            add_executable(
                DKRTrackSelectNative${revision}Tests
                tests/track_select_native_draw_tests.cpp
                src/game/mods/legacy_track_menu.cpp
                src/game/mods/legacy_track_menu_adapter.cpp
                "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/trackmenu_render_names.c"
                "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/texrect_draw_scaled.c"
                "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/texrect_draw.c"
            )
            target_compile_definitions(DKRTrackSelectNative${revision}Tests PRIVATE DKR_TEST_REVISION=${revision})
            target_compile_options(DKRTrackSelectNative${revision}Tests PRIVATE "${guest_fixture_include}")
            target_compile_features(DKRTrackSelectNative${revision}Tests PRIVATE cxx_std_20)
            target_include_directories(
                DKRTrackSelectNative${revision}Tests
                PRIVATE
                    src/game
                    "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}"
                    "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
            )
            if(NOT MSVC)
                target_link_libraries(DKRTrackSelectNative${revision}Tests PRIVATE m)
            endif()
            add_test(NAME DKRTrackSelectNative${revision} COMMAND DKRTrackSelectNative${revision}Tests)
            if(EXISTS "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/filename_symbols.hpp")
                add_executable(
                    DKRFilenameNative${revision}Tests
                    tests/filename_native_draw_tests.cpp
                    "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/filename_render.c"
                )
                target_compile_features(DKRFilenameNative${revision}Tests PRIVATE cxx_std_20)
                target_compile_definitions(DKRFilenameNative${revision}Tests PRIVATE DKR_TEST_REVISION=${revision})
                target_include_directories(
                    DKRFilenameNative${revision}Tests
                    PRIVATE
                        src/game
                        "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}"
                        "${DKR_DEPENDENCIES_DIR}/n64-modern-runtime/N64Recomp/include"
                )
                if(NOT MSVC)
                    target_compile_options(
                        DKRFilenameNative${revision}Tests
                        PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wno-implicit-function-declaration>
                    )
                    target_link_libraries(DKRFilenameNative${revision}Tests PRIVATE m)
                endif()
                add_test(
                    NAME DKRFilenameNative${revision}
                    COMMAND
                        DKRFilenameNative${revision}Tests
                        "${DKR_MEMORY_FIXTURE_ROOT}/fixtures-v${revision}/filename-data.bin"
                )
            endif()
        endforeach()
    endif()
    if(TARGET DKRLegacyGuestIO)
        add_executable(DKRLegacyCacheCapacityTests tests/legacy_cache_capacity_tests.cpp)
        target_link_libraries(DKRLegacyCacheCapacityTests PRIVATE DKRLegacyModCore)
        # The mod launch prepares shared saves, so save_manager.cpp comes along.
        add_executable(
            DKRLegacyDkrmapArtworkTests
            tests/legacy_dkrmap_artwork_tests.cpp
            src/game/dkr_save_codec.cpp
            src/game/rom_revision.cpp
            src/game/startup_performance.cpp
            src/game/save_manager.cpp
            src/game/netplay/experimental_pak.cpp
        )
        target_include_directories(DKRLegacyDkrmapArtworkTests PRIVATE "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include")
        target_link_libraries(DKRLegacyDkrmapArtworkTests PRIVATE DKRLegacyModLaunch)
        add_test(NAME DKRLegacyDkrmapArtwork COMMAND DKRLegacyDkrmapArtworkTests)
        add_executable(DKRLegacyTrackMenuAdapterTests tests/legacy_track_menu_adapter_tests.cpp)
        target_link_libraries(DKRLegacyTrackMenuAdapterTests PRIVATE DKRLegacyGuestIO DKRNetplayCore)
        target_compile_definitions(DKRLegacyTrackMenuAdapterTests PRIVATE DKR_TRACK_MENU_ROLLBACK_TEST=1)
        if(WIN32 AND TARGET rt64)
            target_link_directories(
                DKRLegacyCacheCapacityTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_directories(
                DKRLegacyDkrmapArtworkTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_directories(
                DKRLegacyTrackMenuAdapterTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
        endif()
        add_test(NAME DKRLegacyTrackMenuAdapter COMMAND DKRLegacyTrackMenuAdapterTests)
    endif()

    add_executable(DKROnlineRosterPolicyTests tests/online_roster_policy_tests.cpp)
    target_include_directories(DKROnlineRosterPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKROnlineRosterPolicy COMMAND DKROnlineRosterPolicyTests)

    add_executable(DKROnlineInputPolicyTests tests/online_input_policy_tests.cpp)
    target_include_directories(DKROnlineInputPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKROnlineInputPolicy COMMAND DKROnlineInputPolicyTests)

    add_executable(DKROnlineInputBrokerTests tests/online_input_broker_tests.cpp)
    target_link_libraries(DKROnlineInputBrokerTests PRIVATE DKRNetplayCore)
    add_test(NAME DKROnlineInputBroker COMMAND DKROnlineInputBrokerTests)

    foreach(DKR_TEST_REVISION IN ITEMS 77 80)
        add_executable(
            DKRDeterminismStateHash${DKR_TEST_REVISION}Tests
            tests/determinism_state_hash_tests.cpp
            src/game/determinism_state_hash.cpp
            src/game/netplay/authoritative_state.cpp
        )
        target_include_directories(
            DKRDeterminismStateHash${DKR_TEST_REVISION}Tests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game"
        )
        target_compile_definitions(
            DKRDeterminismStateHash${DKR_TEST_REVISION}Tests
            PRIVATE DKR_TEST_REVISION=${DKR_TEST_REVISION}
        )
        add_test(
            NAME DKRDeterminismStateHash${DKR_TEST_REVISION}
            COMMAND DKRDeterminismStateHash${DKR_TEST_REVISION}Tests
        )
    endforeach()

    add_executable(DKRReplayRecorderTests tests/replay_recorder_tests.cpp)
    target_link_libraries(DKRReplayRecorderTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRReplayRecorder COMMAND DKRReplayRecorderTests)

    add_executable(DKRNetplayAdverseNetworkTests tests/netplay_adverse_network_tests.cpp)
    target_link_libraries(DKRNetplayAdverseNetworkTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRNetplayAdverseNetwork COMMAND DKRNetplayAdverseNetworkTests)

    add_executable(DKRRomBrowserTests tests/rom_browser_tests.cpp)
    target_include_directories(DKRRomBrowserTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    if(MSVC)
        target_compile_options(DKRRomBrowserTests PRIVATE /UNDEBUG)
    else()
        target_compile_options(DKRRomBrowserTests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME DKRRomBrowser COMMAND DKRRomBrowserTests)

    add_executable(
        DKRRomRevisionTests
        tests/rom_revision_tests.cpp
        src/game/rom_revision.cpp
        src/game/startup_performance.cpp
    )
    target_include_directories(
        DKRRomRevisionTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
    )
    if(DKR_TEST_ROM_V77 AND DKR_TEST_ROM_V80_Z64 AND DKR_TEST_ROM_V80_SWAPPED)
        add_test(
            NAME DKRRomRevision
            COMMAND DKRRomRevisionTests "${DKR_TEST_ROM_V80_Z64}" "${DKR_TEST_ROM_V80_SWAPPED}" "${DKR_TEST_ROM_V77}"
        )
    endif()

    add_executable(DKRRevisionAddressesTests tests/revision_addresses_tests.cpp)
    target_include_directories(DKRRevisionAddressesTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRRevisionAddresses COMMAND DKRRevisionAddressesTests)

    add_executable(DKRVehicleContextPolicyTests tests/vehicle_context_policy_tests.cpp)
    target_include_directories(DKRVehicleContextPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRVehicleContextPolicy COMMAND DKRVehicleContextPolicyTests)

    add_executable(DKRSteeringWheelPolicyTests tests/steering_wheel_policy_tests.cpp)
    target_include_directories(DKRSteeringWheelPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRSteeringWheelPolicy COMMAND DKRSteeringWheelPolicyTests)

    add_executable(DKRPresentationPolicyTests tests/presentation_policy_tests.cpp)
    target_include_directories(DKRPresentationPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRPresentationPolicy COMMAND DKRPresentationPolicyTests)

    add_executable(DKRFinishPresentationTests tests/finish_presentation_tests.cpp)
    target_include_directories(DKRFinishPresentationTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRFinishPresentation COMMAND DKRFinishPresentationTests)

    add_executable(DKRPresentationCounterPolicyTests tests/presentation_counter_policy_tests.cpp)
    target_include_directories(DKRPresentationCounterPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRPresentationCounterPolicy COMMAND DKRPresentationCounterPolicyTests)

    add_executable(DKRPresentationRandomPolicyTests tests/presentation_random_policy_tests.cpp)
    target_include_directories(DKRPresentationRandomPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRPresentationRandomPolicy COMMAND DKRPresentationRandomPolicyTests)

    add_executable(DKRModernCameraPolicyTests tests/modern_camera_policy_tests.cpp)
    target_include_directories(DKRModernCameraPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRModernCameraPolicy COMMAND DKRModernCameraPolicyTests)

    add_executable(DKRModernCameraDkrTests tests/modern_camera_dkr_tests.cpp src/game/modern_cam/modern_cam.c)
    target_include_directories(DKRModernCameraDkrTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRModernCameraDkr COMMAND DKRModernCameraDkrTests)

    # The modern_cam library's own behaviour suite, unchanged.
    add_executable(DKRModernCamTests tests/modern_cam_example_test.c src/game/modern_cam/modern_cam.c)
    target_include_directories(DKRModernCamTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game/modern_cam")
    add_test(NAME DKRModernCam COMMAND DKRModernCamTests)
    if(UNIX AND NOT APPLE)
        target_link_libraries(DKRModernCamTests PRIVATE m)
    endif()

    add_executable(DKRWidescreenPolicyTests tests/widescreen_policy_tests.cpp)
    target_include_directories(DKRWidescreenPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRWidescreenPolicy COMMAND DKRWidescreenPolicyTests)

    add_executable(DKRSoundSettingsTests tests/sound_settings_tests.cpp)
    target_compile_features(DKRSoundSettingsTests PRIVATE cxx_std_20)
    target_include_directories(DKRSoundSettingsTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRSoundSettings COMMAND DKRSoundSettingsTests)

    add_executable(DKRStartCancelMessageTests tests/start_cancel_message_tests.cpp)
    target_link_libraries(DKRStartCancelMessageTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRStartCancelMessage COMMAND DKRStartCancelMessageTests)

    add_executable(DKROverlaySettingsTests tests/overlay_settings_tests.cpp)
    target_compile_features(DKROverlaySettingsTests PRIVATE cxx_std_20)
    target_include_directories(DKROverlaySettingsTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKROverlaySettings COMMAND DKROverlaySettingsTests)

    if(DKR_RUNTIME_BUILD_RT64 AND TARGET DKRPortGame)
        # The settings file through the real LoadSettings and SaveSettings; the
        # host preset does not compile runtime_ui.cpp, so this needs the game.
        add_test(
            NAME DKRSettingsRoundTrip
            COMMAND
                "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/settings_round_trip_tests.py"
                "$<TARGET_FILE:DKRPortGame>" "${CMAKE_CURRENT_LIST_DIR}/../tests/fixtures/settings-round-trip"
        )
        set_tests_properties(DKRSettingsRoundTrip PROPERTIES LABELS "runtime" TIMEOUT 180)
        add_executable(DKRSplitScreenRT64Tests tests/split_screen_rt64_tests.cpp)
        target_include_directories(
            DKRSplitScreenRT64Tests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_link_libraries(DKRSplitScreenRT64Tests PRIVATE rt64)
        target_compile_definitions(DKRSplitScreenRT64Tests PRIVATE NOMINMAX)
        if(WIN32)
            target_link_directories(
                DKRSplitScreenRT64Tests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRSplitScreenRT64Tests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRSplitScreenRT64Tests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRSplitScreenRT64Tests>/SDL2.dll"
            )
        else()
            target_link_libraries(DKRSplitScreenRT64Tests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRSplitScreenRT64 COMMAND DKRSplitScreenRT64Tests)

        add_executable(DKRWaterUVTests tests/water_uv_rt64_tests.cpp)
        target_include_directories(
            DKRWaterUVTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_link_libraries(DKRWaterUVTests PRIVATE rt64)
        target_compile_definitions(DKRWaterUVTests PRIVATE NOMINMAX)
        if(WIN32)
            target_link_directories(
                DKRWaterUVTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRWaterUVTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRWaterUVTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRWaterUVTests>/SDL2.dll"
            )
        else()
            target_link_libraries(DKRWaterUVTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRWaterUV COMMAND DKRWaterUVTests)

        add_executable(DKRLiveLodTests tests/live_lod_tests.cpp)
        add_executable(DKRHudGroupsTests tests/hud_group_layout_tests.cpp)
        target_include_directories(
            DKRHudGroupsTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_link_libraries(DKRHudGroupsTests PRIVATE rt64)
        target_compile_definitions(DKRHudGroupsTests PRIVATE NOMINMAX)
        if(WIN32)
            target_link_directories(
                DKRHudGroupsTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRHudGroupsTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRHudGroupsTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRHudGroupsTests>/SDL2.dll"
            )
        else()
            target_link_libraries(DKRHudGroupsTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRHudGroups COMMAND DKRHudGroupsTests)

        add_executable(
            DKRHudEditorTests
            tests/hud_basic_settings_tests.cpp
            src/game/generated/racing_banana_font.c
            src/game/generated/jumpman_font.c
            src/game/generated/selawik_font.c
            "${DKR_RT64_SOURCE}/src/contrib/imgui/backends/imgui_impl_sdlrenderer2.cpp"
        )
        target_include_directories(
            DKRHudEditorTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_link_libraries(DKRHudEditorTests PRIVATE rt64)
        target_compile_definitions(DKRHudEditorTests PRIVATE NOMINMAX)
        if(WIN32)
            target_link_directories(
                DKRHudEditorTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRHudEditorTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRHudEditorTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRHudEditorTests>/SDL2.dll"
            )
        else()
            target_link_libraries(DKRHudEditorTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        if(MSVC)
            target_link_options(DKRHudEditorTests PRIVATE /STACK:262144)
        endif()
        add_test(NAME DKRHudBasicSettings COMMAND DKRHudEditorTests)

        target_include_directories(DKRLiveLodTests PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>")
        target_link_libraries(DKRLiveLodTests PRIVATE rt64)
        target_compile_definitions(DKRLiveLodTests PRIVATE NOMINMAX)
        if(WIN32)
            target_link_directories(
                DKRLiveLodTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRLiveLodTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRLiveLodTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRLiveLodTests>/SDL2.dll"
            )
        else()
            target_link_libraries(DKRLiveLodTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRLiveLod COMMAND DKRLiveLodTests)
        add_executable(DKRGeneratedMipsTests tests/generated_mips_tests.cpp)
        target_include_directories(DKRGeneratedMipsTests PRIVATE "${DKR_RT64_SOURCE}/src/render")
        target_include_directories(
            DKRGeneratedMipsTests
            PRIVATE "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_compile_definitions(DKRGeneratedMipsTests PRIVATE NOMINMAX)
        target_link_libraries(DKRGeneratedMipsTests PRIVATE rt64)
        if(WIN32)
            target_link_directories(
                DKRGeneratedMipsTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRGeneratedMipsTests PRIVATE SDL2)
        else()
            target_link_libraries(DKRGeneratedMipsTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRGeneratedMips COMMAND DKRGeneratedMipsTests)
        add_executable(DKRMipmapLoadingTests tests/mipmap_loading_tests.cpp)
        target_include_directories(
            DKRMipmapLoadingTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src" "$<TARGET_PROPERTY:DKRPortGameCore,INCLUDE_DIRECTORIES>"
        )
        target_compile_definitions(DKRMipmapLoadingTests PRIVATE NOMINMAX)
        target_link_libraries(DKRMipmapLoadingTests PRIVATE rt64)
        if(WIN32)
            target_link_directories(
                DKRMipmapLoadingTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRMipmapLoadingTests PRIVATE SDL2)
            foreach(mipmap_test DKRGeneratedMipsTests DKRMipmapLoadingTests)
                add_custom_command(
                    TARGET ${mipmap_test}
                    POST_BUILD
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different
                        "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                        "$<TARGET_FILE_DIR:${mipmap_test}>/SDL2.dll"
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different
                        "${DKR_RT64_SOURCE}/src/contrib/dxc/bin/x64/dxcompiler.dll"
                        "$<TARGET_FILE_DIR:${mipmap_test}>/dxcompiler.dll"
                    COMMAND
                        "${CMAKE_COMMAND}" -E copy_if_different "${DKR_RT64_SOURCE}/src/contrib/dxc/bin/x64/dxil.dll"
                        "$<TARGET_FILE_DIR:${mipmap_test}>/dxil.dll"
                )
            endforeach()
        else()
            target_link_libraries(DKRMipmapLoadingTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        # Explicit GPU/window check, not a default headless CTest or package step.
        add_test(
            NAME DKRLiveLodPipeline
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/live_lod_pipeline_tests.py"
        )
    endif()

    add_executable(DKRHudLayoutPolicyTests tests/hud_layout_policy_tests.cpp)
    target_include_directories(DKRHudLayoutPolicyTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/game)
    add_test(NAME DKRHudLayoutPolicy COMMAND DKRHudLayoutPolicyTests)

    add_executable(DKRViPresentationPolicyTests tests/vi_presentation_policy_tests.cpp)
    target_include_directories(DKRViPresentationPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRViPresentationPolicy COMMAND DKRViPresentationPolicyTests)

    add_executable(DKRMagicCodePolicyTests tests/magic_code_policy_tests.cpp)
    target_include_directories(DKRMagicCodePolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRMagicCodePolicy COMMAND DKRMagicCodePolicyTests)

    add_executable(DKRMagicCodeRuntimeTests tests/magic_code_runtime_tests.cpp src/game/runtime_magic_codes.cpp)
    target_include_directories(
        DKRMagicCodeRuntimeTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_DEPENDENCIES_DIR}/n64-modern-runtime/N64Recomp/include"
    )
    find_package(Threads REQUIRED)
    target_link_libraries(DKRMagicCodeRuntimeTests PRIVATE Threads::Threads)
    add_test(NAME DKRMagicCodeRuntime COMMAND DKRMagicCodeRuntimeTests)
    if(DKR_RUNTIME_BUILD_GENERATED)
        add_test(
            NAME DKRMagicCodePipeline
            COMMAND
                "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/magic_code_pipeline_tests.py"
                "${DKR_GENERATED_SOURCE_V77}" "${DKR_GENERATED_SOURCE_V80}"
        )
    endif()

    add_executable(DKRQuickRestartPolicyTests tests/quick_restart_policy_tests.cpp)
    target_include_directories(DKRQuickRestartPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRQuickRestartPolicy COMMAND DKRQuickRestartPolicyTests)

    add_executable(DKRCharacterSelectAnimationPolicyTests tests/character_select_animation_policy_tests.cpp)
    target_include_directories(DKRCharacterSelectAnimationPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRCharacterSelectAnimationPolicy COMMAND DKRCharacterSelectAnimationPolicyTests)

    add_executable(DKRCharacterSelectMusicPolicyTests tests/character_select_music_policy_tests.cpp)
    target_include_directories(DKRCharacterSelectMusicPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRCharacterSelectMusicPolicy COMMAND DKRCharacterSelectMusicPolicyTests)

    add_executable(DKRMotionSteeringPolicyTests tests/motion_steering_policy_tests.cpp)
    target_include_directories(DKRMotionSteeringPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRMotionSteeringPolicy COMMAND DKRMotionSteeringPolicyTests)

    add_executable(
        DKRSaveManagerTests
        tests/save_manager_tests.cpp
        src/game/dkr_save_codec.cpp
        src/game/save_manager.cpp
        src/game/netplay/experimental_pak.cpp
    )
    # save_manager.cpp is the shared-saves version, which reads its records
    # index with nlohmann/json.
    target_include_directories(
        DKRSaveManagerTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include"
    )
    # Shared-saves groups identical copies by content hash (dkr::mods::sha256).
    target_link_libraries(DKRSaveManagerTests PRIVATE DKRLegacyModCore)
    add_test(NAME DKRSaveManager COMMAND DKRSaveManagerTests)

    add_executable(DKRSaveStorageTests tests/save_storage_tests.cpp src/game/dkr_save_codec.cpp)
    target_include_directories(DKRSaveStorageTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRSaveStorage COMMAND DKRSaveStorageTests)

    add_executable(DKRAdventureReplayRulesTests tests/adventure_replay_rules_tests.cpp)
    add_test(NAME DKRAdventureReplayRules COMMAND DKRAdventureReplayRulesTests)
    add_executable(DKRSaveCodecTests tests/dkr_save_codec_tests.cpp src/game/dkr_save_codec.cpp)
    target_include_directories(DKRSaveCodecTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRSaveCodec COMMAND DKRSaveCodecTests)

    add_executable(DKRAudioEqualizerTests tests/audio_equalizer_tests.cpp src/game/audio_equalizer.cpp)
    target_include_directories(DKRAudioEqualizerTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRAudioEqualizer COMMAND DKRAudioEqualizerTests)

    add_executable(DKRAudioMixPolicyTests tests/audio_mix_policy_tests.cpp)
    target_include_directories(DKRAudioMixPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRAudioMixPolicy COMMAND DKRAudioMixPolicyTests)

    add_executable(DKRCustomMusicPolicyTests tests/custom_music_policy_tests.cpp)
    target_include_directories(DKRCustomMusicPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRCustomMusicPolicy COMMAND DKRCustomMusicPolicyTests)

    add_executable(DKRCustomMusicDecodeTests tests/custom_music_decode_tests.cpp src/game/custom_music_decode.cpp)
    target_include_directories(
        DKRCustomMusicDecodeTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${CMAKE_CURRENT_LIST_DIR}/third_party/dr_libs"
    )
    # The MP3 fixtures are the addon's, so both sides decode the same files.
    target_compile_definitions(
        DKRCustomMusicDecodeTests
        PRIVATE DKR_MUSIC_FIXTURES="${DKRPORT_ROOT}/tools/blender/tests/fixtures"
    )
    add_test(NAME DKRCustomMusicDecode COMMAND DKRCustomMusicDecodeTests)

    add_executable(
        DKRSoundtrackTests
        tests/soundtrack_tests.cpp
        src/game/soundtrack/library.cpp
        src/game/custom_music_decode.cpp
        src/game/mods/legacy_mod_process.cpp
    )
    target_include_directories(
        DKRSoundtrackTests
        PRIVATE src/game third_party/dr_libs "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include"
    )
    target_link_libraries(DKRSoundtrackTests PRIVATE Threads::Threads)
    add_test(NAME DKRSoundtrack COMMAND DKRSoundtrackTests)

    add_executable(DKRCustomMusicSequenceTests tests/custom_music_sequence_tests.cpp src/game/custom_music_sequence.cpp)
    add_executable(DKRAudioEventQueueTests tests/audio_event_queue_tests.cpp)
    target_include_directories(DKRAudioEventQueueTests PRIVATE src/game "${DKR_RECOMP_SOURCE}/include")
    add_test(NAME DKRAudioEventQueue COMMAND DKRAudioEventQueueTests)
    target_include_directories(DKRCustomMusicSequenceTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    # The cases are the addon's, so both validators read the same songs.
    target_compile_definitions(
        DKRCustomMusicSequenceTests
        PRIVATE DKR_MUSIC_FIXTURES="${DKRPORT_ROOT}/tools/blender/tests/fixtures"
    )
    add_test(NAME DKRCustomMusicSequence COMMAND DKRCustomMusicSequenceTests)

    add_executable(DKRCountdownTonePolicyTests tests/countdown_tone_policy_tests.cpp)
    target_include_directories(DKRCountdownTonePolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRCountdownTonePolicy COMMAND DKRCountdownTonePolicyTests)

    add_executable(DKREightHumansPolicyTests tests/eight_humans_policy_tests.cpp)
    target_compile_features(DKREightHumansPolicyTests PRIVATE cxx_std_20)
    target_include_directories(DKREightHumansPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKREightHumansPolicy COMMAND DKREightHumansPolicyTests)

    add_executable(DKRJointVenturePolicyTests tests/jointventure_policy_tests.cpp)
    target_compile_features(DKRJointVenturePolicyTests PRIVATE cxx_std_20)
    target_include_directories(DKRJointVenturePolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRJointVenturePolicy COMMAND DKRJointVenturePolicyTests)
    add_executable(DKRSeatReturnTests tests/seat_return_tests.cpp)
    target_compile_features(DKRSeatReturnTests PRIVATE cxx_std_20)
    target_link_libraries(DKRSeatReturnTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRSeatReturn COMMAND DKRSeatReturnTests)
    add_executable(DKRAdventureTrophyHandoffTests tests/adventure_trophy_handoff_tests.cpp)
    target_compile_features(DKRAdventureTrophyHandoffTests PRIVATE cxx_std_20)
    target_link_libraries(DKRAdventureTrophyHandoffTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRAdventureTrophyHandoff COMMAND DKRAdventureTrophyHandoffTests)

    add_executable(DKRAchievementAccountTests tests/achievement_account_tests.cpp)
    target_compile_features(DKRAchievementAccountTests PRIVATE cxx_std_20)
    target_include_directories(DKRAchievementAccountTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRAchievementAccount COMMAND DKRAchievementAccountTests)

    add_executable(DKRRendererUploadTests tests/renderer_upload_tests.cpp)
    target_include_directories(DKRRendererUploadTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_compile_features(DKRRendererUploadTests PRIVATE cxx_std_20)
    add_test(NAME DKRRendererUpload COMMAND DKRRendererUploadTests)
    add_executable(DKRRendererSnapshotTests tests/renderer_snapshot_tests.cpp src/game/renderer_snapshot.cpp)
    target_include_directories(DKRRendererSnapshotTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRRendererSnapshot COMMAND DKRRendererSnapshotTests)

    add_executable(DKRPresentationIdentityTests tests/presentation_identity_tests.cpp)
    target_include_directories(DKRPresentationIdentityTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRPresentationIdentity COMMAND DKRPresentationIdentityTests)

    add_executable(DKRInterpolationStatePolicyTests tests/interpolation_state_policy_tests.cpp)
    target_include_directories(DKRInterpolationStatePolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRInterpolationStatePolicy COMMAND DKRInterpolationStatePolicyTests)

    if(DKR_RUNTIME_BUILD_RT64)
        add_executable(
            DKRTheatreFramesTests
            tests/theatre_frames_tests.cpp
            "${DKR_RT64_SOURCE}/src/contrib/miniz/miniz.c"
        )
        target_include_directories(
            DKRTheatreFramesTests
            PRIVATE
                src/game
                "${DKR_RT64_SOURCE}/src/contrib"
                "${DKR_MODERN_RUNTIME_SOURCE}/ultramodern/include"
                "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
        )
        if(WIN32)
            target_compile_definitions(DKRTheatreFramesTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        endif()
        add_test(NAME DKRTheatreFrames COMMAND DKRTheatreFramesTests)
        add_executable(
            DKRCustomTracksTests
            tests/custom_tracks_tests.cpp
            src/game/custom_tracks.cpp
            src/game/custom_music_sequence.cpp
            "${DKR_RT64_SOURCE}/src/contrib/miniz/miniz.c"
        )
        target_include_directories(
            DKRCustomTracksTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_RT64_SOURCE}/src/contrib"
        )
        add_test(NAME DKRCustomTracks COMMAND DKRCustomTracksTests)
        add_executable(
            DKRCustomTracksRuntimeTests
            tests/custom_tracks_runtime_tests.cpp
            tests/offline_mod_test_boundaries.cpp
            src/game/custom_tracks_hooks.cpp
            src/game/custom_tracks.cpp
            src/game/custom_music_sequence.cpp
            "${DKR_RT64_SOURCE}/src/contrib/miniz/miniz.c"
        )
        target_include_directories(
            DKRCustomTracksRuntimeTests
            PRIVATE
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
                "${DKR_RT64_SOURCE}/src/contrib"
                "${DKR_DEPENDENCIES_DIR}/n64-modern-runtime/N64Recomp/include"
        )
        target_compile_definitions(DKRCustomTracksRuntimeTests PRIVATE DKR_EXPERIMENTAL_RACE_TEST)
        dkr_guest_symbols(DKRCustomTracksRuntimeTests)
        add_test(NAME DKRCustomTracksRuntime COMMAND DKRCustomTracksRuntimeTests)
        add_executable(
            DKRCustomTracksGuestTests
            tests/custom_tracks_guest_tests.cpp
            tests/offline_mod_test_boundaries.cpp
            src/game/custom_tracks.cpp
            src/game/custom_tracks_hooks.cpp
            src/game/custom_music_sequence.cpp
            "${DKR_RT64_SOURCE}/src/contrib/miniz/miniz.c"
        )
        target_include_directories(
            DKRCustomTracksGuestTests
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_RT64_SOURCE}/src/contrib" "${DKR_RECOMP_SOURCE}/include"
        )
        dkr_guest_symbols(DKRCustomTracksGuestTests)
        add_test(NAME DKRCustomTracksGuest COMMAND DKRCustomTracksGuestTests)
        add_executable(
            DKRCustomMusicRuntimeTests
            tests/custom_music_runtime_tests.cpp
            tests/offline_mod_test_boundaries.cpp
            src/game/custom_music.cpp
            src/game/custom_music_decode.cpp
            src/game/custom_music_sequence.cpp
            src/game/custom_tracks.cpp
            src/game/custom_tracks_hooks.cpp
            "${DKR_RT64_SOURCE}/src/contrib/miniz/miniz.c"
        )
        target_include_directories(
            DKRCustomMusicRuntimeTests
            PRIVATE
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
                "${DKR_RT64_SOURCE}/src/contrib"
                "${CMAKE_CURRENT_LIST_DIR}/third_party/dr_libs"
                "${DKR_RECOMP_SOURCE}/include"
        )
        target_compile_definitions(
            DKRCustomMusicRuntimeTests
            PRIVATE DKR_MUSIC_FIXTURES="${DKRPORT_ROOT}/tools/blender/tests/fixtures"
        )
        find_package(Threads REQUIRED)
        target_link_libraries(DKRCustomMusicRuntimeTests PRIVATE Threads::Threads)
        dkr_guest_symbols(DKRCustomMusicRuntimeTests)
        add_test(NAME DKRCustomMusicRuntime COMMAND DKRCustomMusicRuntimeTests)
    endif()
    add_executable(DKRPresentationMarkerPolicyTests tests/presentation_marker_policy_tests.cpp)
    target_include_directories(DKRPresentationMarkerPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRPresentationMarkerPolicy COMMAND DKRPresentationMarkerPolicyTests)

    add_executable(DKRRiceTexturePackPolicyTests tests/rice_texture_pack_policy_tests.cpp)
    target_include_directories(DKRRiceTexturePackPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRRiceTexturePackPolicy COMMAND DKRRiceTexturePackPolicyTests)

    add_executable(DKRTexturePackBrowserPolicyTests tests/texture_pack_browser_policy_tests.cpp)
    target_include_directories(DKRTexturePackBrowserPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRTexturePackBrowserPolicy COMMAND DKRTexturePackBrowserPolicyTests)

    add_executable(DKRLauncherRenderPolicyTests tests/launcher_render_policy_tests.cpp)
    target_include_directories(DKRLauncherRenderPolicyTests PRIVATE src/game)
    add_test(NAME DKRLauncherRenderPolicy COMMAND DKRLauncherRenderPolicyTests)
    if(DKR_RUNTIME_BUILD_RT64 AND TARGET rt64 AND NOT ANDROID AND NOT IOS)
        add_executable(DKRGraphicsLaunchTests tests/graphics_launch_tests.cpp src/game/graphics_launch.cpp)
        target_include_directories(DKRGraphicsLaunchTests PRIVATE src/game)
        target_link_libraries(DKRGraphicsLaunchTests PRIVATE ultramodern librecomp DKRUpdateInstall)
        if(WIN32)
            target_compile_definitions(DKRGraphicsLaunchTests PRIVATE NOMINMAX)
            target_include_directories(
                DKRGraphicsLaunchTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/include"
            )
            target_link_libraries(DKRGraphicsLaunchTests PRIVATE SDL2 setupapi)
            add_custom_command(
                TARGET DKRGraphicsLaunchTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRGraphicsLaunchTests>/SDL2.dll"
            )
        else()
            target_include_directories(DKRGraphicsLaunchTests PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(DKRGraphicsLaunchTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRGraphicsLaunch COMMAND DKRGraphicsLaunchTests)
    endif()

    if(DKR_RUNTIME_BUILD_RT64 AND TARGET rt64)
        add_executable(
            DKRLauncherSoftwarePixelsTests
            tests/launcher_software_pixels_tests.cpp
            "${DKR_RT64_SOURCE}/src/contrib/imgui/backends/imgui_impl_sdlrenderer2.cpp"
        )
        target_include_directories(DKRLauncherSoftwarePixelsTests PRIVATE src/game)
        target_include_directories(DKRLauncherSoftwarePixelsTests PRIVATE "${DKR_RT64_SOURCE}/src/contrib/imgui")
        target_link_libraries(DKRLauncherSoftwarePixelsTests PRIVATE rt64)
        if(WIN32)
            target_include_directories(
                DKRLauncherSoftwarePixelsTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/include"
            )
            target_link_directories(
                DKRLauncherSoftwarePixelsTests
                PRIVATE "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64"
            )
            target_link_libraries(DKRLauncherSoftwarePixelsTests PRIVATE SDL2)
            add_custom_command(
                TARGET DKRLauncherSoftwarePixelsTests
                POST_BUILD
                COMMAND
                    "${CMAKE_COMMAND}" -E copy_if_different
                    "${DKR_RT64_SOURCE}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.dll"
                    "$<TARGET_FILE_DIR:DKRLauncherSoftwarePixelsTests>/SDL2.dll"
            )
        else()
            target_include_directories(DKRLauncherSoftwarePixelsTests PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(DKRLauncherSoftwarePixelsTests PRIVATE ${SDL2_LIBRARIES})
        endif()
        add_test(NAME DKRLauncherSoftwarePixels COMMAND DKRLauncherSoftwarePixelsTests)
        if(APPLE)
            add_executable(DKRMacOSMetalHandoffTests tests/macos_metal_handoff_tests.mm src/game/runtime_metal_layer.mm)
            target_compile_options(DKRMacOSMetalHandoffTests PRIVATE -fobjc-arc)
            target_include_directories(DKRMacOSMetalHandoffTests PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(
                DKRMacOSMetalHandoffTests
                PRIVATE ${SDL2_LIBRARIES} "-framework Cocoa" "-framework QuartzCore"
            )
            add_test(NAME DKRMacOSMetalHandoff COMMAND DKRMacOSMetalHandoffTests)
            add_executable(DKRMacOSMetalOverlayTests tests/macos_metal_overlay_tests.mm src/game/runtime_metal_layer.mm)
            target_compile_options(DKRMacOSMetalOverlayTests PRIVATE -fobjc-arc)
            target_include_directories(
                DKRMacOSMetalOverlayTests
                PRIVATE
                    ${SDL2_INCLUDE_DIRS}
                    "${DKR_RT64_SOURCE}/src/contrib"
                    "${DKR_RT64_SOURCE}/src"
                    "${DKR_RT64_SOURCE}/src/contrib/imgui"
                    "${DKR_RT64_SOURCE}/src/contrib/hlslpp/include"
            )
            target_link_libraries(DKRMacOSMetalOverlayTests PRIVATE rt64 ${SDL2_LIBRARIES})
            add_test(NAME DKRMacOSMetalOverlay COMMAND DKRMacOSMetalOverlayTests)
        endif()
    endif()

    add_executable(DKRUiNotificationPolicyTests tests/ui_notification_policy_tests.cpp)
    target_include_directories(DKRUiNotificationPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRUiNotificationPolicy COMMAND DKRUiNotificationPolicyTests)

    add_executable(DKRIntroTailPolicyTests tests/intro_tail_policy_tests.cpp)
    target_include_directories(DKRIntroTailPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRIntroTailPolicy COMMAND DKRIntroTailPolicyTests)

    add_executable(DKRStartupFlowTests tests/startup_flow_tests.cpp)
    target_include_directories(DKRStartupFlowTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRStartupFlow COMMAND DKRStartupFlowTests)
    add_executable(DKRStartupFlowGuestTests tests/startup_flow_guest_tests.cpp src/game/startup_flow.cpp)
    target_include_directories(
        DKRStartupFlowGuestTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
    )
    dkr_guest_symbols(DKRStartupFlowGuestTests)
    add_test(NAME DKRStartupFlowGuest COMMAND DKRStartupFlowGuestTests)
    add_executable(DKRRevisionAddressesCurrentTests tests/revision_addresses_current_tests.cpp)
    target_include_directories(DKRRevisionAddressesCurrentTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRRevisionAddressesCurrent COMMAND DKRRevisionAddressesCurrentTests)
    # Explicit for the current tree, also compatible with main's centralized
    # assertion policy (which covers these new targets automatically).
    foreach(startup_test IN ITEMS DKRStartupFlowTests DKRStartupFlowGuestTests)
        if(MSVC)
            target_compile_options(${startup_test} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${startup_test} PRIVATE -UNDEBUG)
        endif()
    endforeach()

    add_executable(DKRSchedulerEventPolicyTests tests/scheduler_event_policy_tests.cpp)
    target_include_directories(DKRSchedulerEventPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRSchedulerEventPolicy COMMAND DKRSchedulerEventPolicyTests)

    add_executable(DKRControllerFaceEtiquetteTests tests/controller_face_etiquette_tests.cpp)
    target_include_directories(DKRControllerFaceEtiquetteTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRControllerFaceEtiquette COMMAND DKRControllerFaceEtiquetteTests)

    add_executable(DKRControllerAssignmentPolicyTests tests/controller_assignment_policy_tests.cpp)
    target_include_directories(DKRControllerAssignmentPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRControllerAssignmentPolicy COMMAND DKRControllerAssignmentPolicyTests)

    add_executable(DKRInputBackendPolicyTests tests/input_backend_policy_tests.cpp)
    target_include_directories(DKRInputBackendPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRInputBackendPolicy COMMAND DKRInputBackendPolicyTests)

    add_executable(DKRControllerMappingPolicyTests tests/controller_mapping_policy_tests.cpp)
    target_include_directories(DKRControllerMappingPolicyTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRControllerMappingPolicy COMMAND DKRControllerMappingPolicyTests)

    add_executable(DKRControllerDatabaseTests tests/controller_database_tests.cpp)
    add_test(
        NAME DKRControllerDatabase
        COMMAND DKRControllerDatabaseTests "${CMAKE_CURRENT_LIST_DIR}/../assets/controllers/gamecontrollerdb.txt"
    )

    add_executable(DKRInputProfileTests tests/input_profile_tests.cpp src/game/runtime_input.cpp)
    target_include_directories(DKRInputProfileTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_compile_definitions(DKRInputProfileTests PRIVATE DKR_RUNTIME_HAS_RT64=0)
    if(MSVC)
        target_compile_options(DKRInputProfileTests PRIVATE /UNDEBUG)
    else()
        target_compile_options(DKRInputProfileTests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME DKRInputProfile COMMAND DKRInputProfileTests)

    add_executable(DKRModStoreHistoryTests tests/mod_store_history_tests.cpp)
    target_compile_features(DKRModStoreHistoryTests PRIVATE cxx_std_20)
    target_include_directories(
        DKRModStoreHistoryTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_RT64_SOURCE}/src/contrib"
    )
    add_test(NAME DKRModStoreHistory COMMAND DKRModStoreHistoryTests)

    if(TARGET DKRLegacyModCore AND TARGET DKRUpdateInstall)
        add_executable(DKROnlineSetupTests tests/online_setup_tests.cpp)
        target_compile_features(DKROnlineSetupTests PRIVATE cxx_std_20)
        target_compile_definitions(DKROnlineSetupTests PRIVATE NOMINMAX)
        target_include_directories(DKROnlineSetupTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
        target_link_libraries(DKROnlineSetupTests PRIVATE DKRLegacyModCore DKRUpdateInstall)
        add_test(NAME DKROnlineSetup COMMAND DKROnlineSetupTests)
        set_tests_properties(DKROnlineSetup PROPERTIES TIMEOUT 60)
    endif()

    add_executable(DKRCharacterPortraitTests tests/character_portrait_tests.cpp)
    target_compile_features(DKRCharacterPortraitTests PRIVATE cxx_std_20)
    target_compile_definitions(DKRCharacterPortraitTests PRIVATE NOMINMAX)
    target_link_libraries(DKRCharacterPortraitTests PRIVATE DKRCharacterPortraits)
    add_test(NAME DKRCharacterPortraits COMMAND DKRCharacterPortraitTests)
    set_tests_properties(DKRCharacterPortraits PROPERTIES TIMEOUT 30)

    add_executable(DKRProfilePictureTests tests/profile_picture_tests.cpp)
    target_compile_features(DKRProfilePictureTests PRIVATE cxx_std_20)
    target_include_directories(
        DKRProfilePictureTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_RT64_SOURCE}/src/contrib"
    )
    add_test(NAME DKRProfilePictures COMMAND DKRProfilePictureTests)

    add_executable(DKROnlineProfileTests tests/online_profile_tests.cpp)
    target_compile_features(DKROnlineProfileTests PRIVATE cxx_std_20)
    target_include_directories(DKROnlineProfileTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKROnlineProfile COMMAND DKROnlineProfileTests)
    set_tests_properties(DKROnlineProfile PROPERTIES TIMEOUT 30)
    dkr_add_look_behind_check()
    include(cmake/OnlineStability.cmake)
    dkr_add_online_stability()
    include(cmake/ModStoreCommunity.cmake)
    dkr_add_mod_store_community_tests()

    add_executable(DKRProfileBridgeTests tests/profile_bridge_tests.cpp)
    target_compile_features(DKRProfileBridgeTests PRIVATE cxx_std_20)
    target_include_directories(DKRProfileBridgeTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_link_libraries(DKRProfileBridgeTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRProfileBridge COMMAND DKRProfileBridgeTests)

    add_executable(DKRLauncherSignInTests tests/launcher_sign_in_tests.cpp)
    target_include_directories(DKRLauncherSignInTests PRIVATE src/game)
    target_link_libraries(DKRLauncherSignInTests PRIVATE DKRLauncherQr)
    add_test(NAME DKRLauncherSignIn COMMAND DKRLauncherSignInTests)
    set_tests_properties(DKRProfileBridge PROPERTIES TIMEOUT 30)

    # The self-test autopilot's steering maths, driven around synthetic tracks.
    add_executable(DKRCheckAutopilotTests tests/check_autopilot_tests.cpp)
    target_compile_features(DKRCheckAutopilotTests PRIVATE cxx_std_20)
    target_link_libraries(DKRCheckAutopilotTests PRIVATE DKRNetplayCore)
    dkr_guest_symbols(DKRCheckAutopilotTests)
    add_test(NAME DKRCheckAutopilot COMMAND DKRCheckAutopilotTests)

    # The names self-test racers join a lobby under.
    add_executable(DKRCheckNamesTests tests/check_names_tests.cpp)
    target_compile_features(DKRCheckNamesTests PRIVATE cxx_std_20)
    target_include_directories(DKRCheckNamesTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_link_libraries(DKRCheckNamesTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRCheckNames COMMAND DKRCheckNamesTests)

    # When the in-race "waiting for racers" notice is shown.
    add_executable(DKRWaitNoticeTests tests/wait_notice_tests.cpp)
    target_compile_features(DKRWaitNoticeTests PRIVATE cxx_std_20)
    target_include_directories(DKRWaitNoticeTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    add_test(NAME DKRWaitNotice COMMAND DKRWaitNoticeTests)

    # Compile the production residency algorithm with synthetic cache interfaces.
    add_executable(DKRLiquidResidencyTests tests/liquid_residency_tests.cpp)
    target_compile_features(DKRLiquidResidencyTests PRIVATE cxx_std_20)
    dkr_guest_symbols(DKRLiquidResidencyTests)
    target_include_directories(
        DKRLiquidResidencyTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/tests/water_residency_stubs" "${CMAKE_CURRENT_LIST_DIR}/src/game"
    )
    add_test(NAME DKRLiquidResidencyChecks COMMAND DKRLiquidResidencyTests)
    set_tests_properties(DKRLiquidResidencyChecks PROPERTIES LABELS "host;runtime;graphics" TIMEOUT 60)

    add_executable(DKRRaceReleaseTests tests/race_release_tests.cpp)
    add_executable(DKRSpectatorHandlerTests tests/spectator_handler_tests.cpp)
    # Negative control: the same fixture and production party runtime, with the
    # pre-repair release rule from tests/historical/race_release ahead of
    # src/game for <party_release.hpp>. It must fail at the first post-load
    # release, which proves DKRRaceReleaseChecks catches that regression.
    add_executable(DKRRaceReleaseBeforeTests tests/race_release_tests.cpp)
    target_include_directories(
        DKRRaceReleaseBeforeTests
        BEFORE
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/tests/historical/race_release"
    )
    foreach(party_test DKRRaceReleaseTests DKRSpectatorHandlerTests DKRRaceReleaseBeforeTests)
        target_compile_features(${party_test} PRIVATE cxx_std_20)
        target_include_directories(
            ${party_test}
            PRIVATE
                "${CMAKE_CURRENT_LIST_DIR}/src/game"
                "${CMAKE_CURRENT_LIST_DIR}/tests/replay_probe"
                "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
                "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include"
        )
        target_link_libraries(${party_test} PRIVATE DKRNetplayCore)
    endforeach()
    add_test(NAME DKRRaceReleaseChecks COMMAND DKRRaceReleaseTests)
    add_test(NAME DKRSpectatorHandlerChecks COMMAND DKRSpectatorHandlerTests)
    set_tests_properties(DKRRaceReleaseChecks DKRSpectatorHandlerChecks PROPERTIES LABELS "host;runtime" TIMEOUT 60)
    # The marker is printed only by the fixture's failure handler (exit 1), so
    # a pass, a crash or a different assertion all fail this control.
    add_test(NAME DKRRaceReleaseBeforeChecks COMMAND DKRRaceReleaseBeforeTests)
    set_tests_properties(
        DKRRaceReleaseBeforeChecks
        PROPERTIES
            LABELS "host;runtime"
            TIMEOUT 60
            PASS_REGULAR_EXPRESSION "REGRESSION FAILURE: FIRST POST-LOAD RELEASE WAS DISCARDED"
            FAIL_REGULAR_EXPRESSION "regression checks passed"
    )
    # The synthetic multi-peer runs perform much more work under CPU emulation.
    if(CMAKE_CROSSCOMPILING AND CMAKE_CROSSCOMPILING_EMULATOR)
        set_tests_properties(DKRRaceReleaseChecks DKRRaceReleaseBeforeChecks PROPERTIES TIMEOUT 240)
    endif()

    add_executable(DKRSpectatorAdmissionTests tests/spectator_admission_tests.cpp)
    # Negative control: the same fixture compiles the production resident music
    # TU with tests/historical/spectator_admission ahead of src/game for
    # <resident_music_admission.hpp> (no observer arm). That definition wins
    # over DKRLegacyModLaunch's archive member. It must fail at the first cold
    # observer admission, which proves DKRSpectatorAdmissionChecks catches it.
    add_executable(DKRSpectatorAdmissionBeforeTests tests/spectator_admission_tests.cpp src/game/resident_music.cpp)
    target_include_directories(
        DKRSpectatorAdmissionBeforeTests
        BEFORE
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/tests/historical/spectator_admission"
    )
    target_include_directories(
        DKRSpectatorAdmissionBeforeTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game/mods" "${CMAKE_CURRENT_LIST_DIR}/tests/replay_probe"
    )
    foreach(admission_test DKRSpectatorAdmissionTests DKRSpectatorAdmissionBeforeTests)
        target_compile_features(${admission_test} PRIVATE cxx_std_20)
        target_include_directories(${admission_test} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
        target_link_libraries(${admission_test} PRIVATE DKRLegacyModLaunch)
    endforeach()
    add_test(NAME DKRSpectatorAdmissionChecks COMMAND DKRSpectatorAdmissionTests)
    set_tests_properties(DKRSpectatorAdmissionChecks PROPERTIES LABELS "host;runtime" TIMEOUT 60)
    add_test(NAME DKRSpectatorAdmissionBeforeChecks COMMAND DKRSpectatorAdmissionBeforeTests)
    set_tests_properties(
        DKRSpectatorAdmissionBeforeChecks
        PROPERTIES
            LABELS "host;runtime"
            TIMEOUT 60
            PASS_REGULAR_EXPRESSION
                "SPECTATOR ADMISSION FAILURE: Custom music was not prepared at a confirmed loading boundary[.]"
            FAIL_REGULAR_EXPRESSION "spectator admission checks passed"
    )

    # The owned native entry's checkpointed heap prefix (probe_native_entry.h),
    # compiled as C against the real recomp register ABI.
    foreach(revision IN ITEMS 77 80)
        set(entry_test DKRMemoryOwned${revision}Tests)
        add_executable(${entry_test} tests/memory_owned_entry_tests.cpp tests/memory_owned_entry_driver.c)
        target_compile_features(${entry_test} PRIVATE cxx_std_20)
        target_compile_definitions(${entry_test} PRIVATE DKR_MEMORY_TEST_REVISION=${revision})
        target_include_directories(
            ${entry_test}
            PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
        )
        add_test(NAME DKRMemoryOwned${revision}Checks COMMAND ${entry_test})
        set_tests_properties(DKRMemoryOwned${revision}Checks PROPERTIES LABELS "host;runtime" TIMEOUT 30)
    endforeach()

    # The owned native menu dispatch body (probe_native_fields.h) per revision.
    # Before substitutes only the historical notification policy (event <= 17)
    # and must fail with exactly exit 1, the first newer notification it refuses.
    foreach(revision IN ITEMS 77 80)
        foreach(control IN ITEMS Current Before)
            set(menu_test DKROnlineMenu${revision}${control}Tests)
            add_executable(${menu_test} tests/owned_menu_tests.c)
            target_compile_features(${menu_test} PRIVATE c_std_17)
            target_compile_definitions(${menu_test} PRIVATE DKR_PROBE_HAS_FULL_SCENES=1 DKR_PROBE_REVISION=${revision})
            target_include_directories(
                ${menu_test}
                PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
            )
            if(control STREQUAL "Before")
                target_compile_definitions(${menu_test} PRIVATE DKR_MENU_OLD_CONTROL=1)
                add_test(
                    NAME DKROnlineMenu${revision}BeforeChecks
                    COMMAND
                        "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/expect_exit.py" 1
                        "$<TARGET_FILE:${menu_test}>"
                )
                set_tests_properties(DKROnlineMenu${revision}BeforeChecks PROPERTIES LABELS "host;runtime" TIMEOUT 30)
            else()
                add_test(NAME DKROnlineMenu${revision}Checks COMMAND ${menu_test})
                set_tests_properties(DKROnlineMenu${revision}Checks PROPERTIES LABELS "host;runtime" TIMEOUT 30)
            endif()
        endforeach()
    endforeach()

    add_executable(DKRLiveFovTests tests/live_fov_tests.cpp)
    target_compile_features(DKRLiveFovTests PRIVATE cxx_std_20)
    target_include_directories(
        DKRLiveFovTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
    )
    add_test(NAME DKRLiveFov COMMAND DKRLiveFovTests)

    add_executable(DKRGuestCallContextTests tests/guest_call_context_tests.cpp)
    target_compile_features(DKRGuestCallContextTests PRIVATE cxx_std_20)
    target_include_directories(
        DKRGuestCallContextTests
        PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game" "${DKR_MODERN_RUNTIME_SOURCE}/N64Recomp/include"
    )
    add_test(NAME DKRGuestCallContext COMMAND DKRGuestCallContextTests)

    add_executable(DKRDirectoryLifecycleTests tests/directory_lifecycle_tests.cpp)
    target_compile_features(DKRDirectoryLifecycleTests PRIVATE cxx_std_20)
    target_include_directories(
        DKRDirectoryLifecycleTests
        PRIVATE
            "${CMAKE_CURRENT_LIST_DIR}/src/game"
            "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include"
            "${DKR_MODERN_RUNTIME_SOURCE}/thirdparty"
    )
    target_link_libraries(DKRDirectoryLifecycleTests PRIVATE DKRNetplayCore)
    add_test(NAME DKRDirectoryLifecycle COMMAND DKRDirectoryLifecycleTests)
    set_tests_properties(DKRDirectoryLifecycle PROPERTIES TIMEOUT 30)

    add_executable(DKRStabilityTransferTests tests/online_mod_transfer_tests.cpp)
    target_compile_features(DKRStabilityTransferTests PRIVATE cxx_std_20)
    target_link_libraries(DKRStabilityTransferTests PRIVATE DKRLegacyModCore)
    add_test(NAME DKRStabilityTransferChecks COMMAND DKRStabilityTransferTests)
    set_tests_properties(DKRStabilityTransferChecks PROPERTIES LABELS "host;runtime" TIMEOUT 60)

    add_executable(DKROfflineRetentionTests tests/offline_retention_tests.cpp)
    target_compile_features(DKROfflineRetentionTests PRIVATE cxx_std_20)
    target_include_directories(DKROfflineRetentionTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_link_libraries(DKROfflineRetentionTests PRIVATE DKRLegacyImportLibrary Threads::Threads)
    add_test(
        NAME DKROfflineRetentionChecks
        COMMAND
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/tests/run_private_fixture.py"
            "$<TARGET_FILE:DKROfflineRetentionTests>"
    )
    set_tests_properties(DKROfflineRetentionChecks PROPERTIES LABELS "host;runtime" TIMEOUT 60)

    # Former release-layer fixtures now exercise the production headers directly.
    add_executable(DKRGraphicsHandoffTests tests/graphics_handoff_tests.cpp)
    target_compile_features(DKRGraphicsHandoffTests PRIVATE cxx_std_20)
    target_include_directories(DKRGraphicsHandoffTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_link_libraries(DKRGraphicsHandoffTests PRIVATE Threads::Threads)
    add_test(NAME DKRGraphicsHandoffChecks COMMAND DKRGraphicsHandoffTests)
    set_tests_properties(DKRGraphicsHandoffChecks PROPERTIES LABELS "host;runtime;graphics" TIMEOUT 60)

    add_executable(DKRRenderStabilityTests tests/render_stability_tests.cpp)
    target_compile_features(DKRRenderStabilityTests PRIVATE cxx_std_20)
    target_include_directories(DKRRenderStabilityTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/game")
    target_link_libraries(DKRRenderStabilityTests PRIVATE Threads::Threads)
    add_test(NAME DKRRenderStabilityChecks COMMAND DKRRenderStabilityTests)
    set_tests_properties(DKRRenderStabilityChecks PROPERTIES LABELS "host;runtime;graphics" TIMEOUT 60)

    add_test(
        NAME DKRTestAssertionContract
        COMMAND
            "${CMAKE_COMMAND}" "-DTEST_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/test-assertion-contract"
            "-DTEST_GENERATOR=${CMAKE_GENERATOR}" "-DTEST_C_COMPILER=${CMAKE_C_COMPILER}"
            "-DTEST_CXX_COMPILER=${CMAKE_CXX_COMPILER}" "-DTEST_CTEST_COMMAND=${CMAKE_CTEST_COMMAND}" -P
            "${CMAKE_CURRENT_LIST_DIR}/tests/cmake/test_assertions.cmake"
    )
    set_tests_properties(DKRTestAssertionContract PROPERTIES TIMEOUT 120)
endif()

if(BUILD_TESTING AND NOT ANDROID AND TARGET DKRLegacyModCore)
    add_executable(DKRTrackLabAccessTests tests/track_lab_access_tests.cpp)
    add_executable(DKRTrackLabViewportTests tests/track_lab_viewport_tests.cpp src/game/track_lab/viewport.cpp)
    target_compile_definitions(DKRTrackLabViewportTests PRIVATE DKR_TRACK_LAB_HEADLESS)
    add_library(
        DKRTrackLabTools
        STATIC
        src/game/track_lab/workshop.cpp
        src/game/track_lab/export.cpp
        src/game/track_lab/import.cpp
    )
    target_link_libraries(DKRTrackLabTools PUBLIC DKRLegacyModCore)
    target_include_directories(DKRTrackLabTools PUBLIC src/game "${DKR_LIBDATACHANNEL_SOURCE}/deps/json/include")
    add_executable(DKRTrackLabExportTests tests/track_lab_export_tests.cpp)
    add_executable(DKRTrackLabWorkshopTests tests/track_lab_workshop_tests.cpp)
    add_executable(DKRTrackLabImportTests tests/track_lab_import_tests.cpp)
    add_executable(DKRTrackLabModellingTests tests/track_lab_modelling_tests.cpp src/game/track_lab/modelling.cpp)
    target_compile_definitions(DKRTrackLabModellingTests PRIVATE DKR_TRACK_LAB_HEADLESS)
    add_executable(
        DKRTrackLabPreviewTests
        tests/track_lab_preview_tests.cpp
        src/game/custom_tracks.cpp
        src/game/custom_music_sequence.cpp
    )
    foreach(
        lab_test
        Access
        Viewport
        Export
        Workshop
        Import
        Modelling
        Preview
    )
        target_link_libraries(DKRTrackLab${lab_test}Tests PRIVATE DKRTrackLabTools)
        add_test(NAME DKRTrackLab${lab_test} COMMAND DKRTrackLab${lab_test}Tests)
    endforeach()
endif()
