cmake_minimum_required(VERSION 3.24)

project(NativeTransmission
    VERSION 0.10.1 # x-release-please-version
    DESCRIPTION "Manual transmission VISE plugin for supported title build 1.0.2.1, forked from Eq-Transmission-control / Manual-6"
    LANGUAGES CXX)

option(MT_BUILD_TESTS "Build the core unit tests" ON)
option(MT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(MT_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer (non-MSVC)" OFF)
set(MT_VISE_SDK_DIR "" CACHE PATH "Use a local VISE sdk/include folder instead of downloading the SDK")
set(MT_VISE_TAG "7dfdc11b2123dc3cf6a613cf1873e6679faa2f30" CACHE STRING "VISE release commit whose SDK headers we build against") # v1.0.1

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Static CRT: the .asi must not depend on whichever runtime DLLs sit beside the runner.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

# ---- VISE SDK (headers only) -------------------------------------------------
# SOURCE_SUBDIR points at a folder without a CMakeLists.txt, so FetchContent only
# downloads VISE; we never build VISE itself.
if(MT_VISE_SDK_DIR)
    set(_vise_include "${MT_VISE_SDK_DIR}")
    set(_vise_core_include "${MT_VISE_SDK_DIR}/../../core/include")
else()
    FetchContent_Declare(vise
        GIT_REPOSITORY https://github.com/letilav0/VISE.git
        GIT_TAG        ${MT_VISE_TAG} # v1.0.1
        SOURCE_SUBDIR  sdk/include)
    FetchContent_MakeAvailable(vise)
    set(_vise_include "${vise_SOURCE_DIR}/sdk/include")
    set(_vise_core_include "${vise_SOURCE_DIR}/core/include")
endif()
if(NOT EXISTS "${_vise_include}/vise.h")
    message(FATAL_ERROR "vise.h not found in ${_vise_include}")
endif()
if(NOT EXISTS "${_vise_core_include}/vise/game_ui.hpp")
    message(FATAL_ERROR "vise/game_ui.hpp not found in ${_vise_core_include}")
endif()
# vise.h, plus VISE's core/include for its game UI table (vise/game_ui.hpp: the
# gauge prompt's game atlas), which the SDK folder doesn't ship.
add_library(mt_vise_sdk INTERFACE)
target_include_directories(mt_vise_sdk SYSTEM INTERFACE "${_vise_include}" "${_vise_core_include}")

# ---- MinHook (inline hooks outside the game image: SDL3.dll, D3 path B) ------
# SOURCE_SUBDIR points at a folder without a CMakeLists.txt, so FetchContent only
# downloads it; we compile its five sources ourselves (its CMakeLists predates CMake 4).
if(WIN32)
    enable_language(C)
    FetchContent_Declare(minhook
        GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
        GIT_TAG        c3fcafdc10146beb5919319d0683e44e3c30d537 # v1.3.4
        SOURCE_SUBDIR  include)
    FetchContent_MakeAvailable(minhook)
    add_library(mt_minhook STATIC
        ${minhook_SOURCE_DIR}/src/buffer.c
        ${minhook_SOURCE_DIR}/src/hook.c
        ${minhook_SOURCE_DIR}/src/trampoline.c
        ${minhook_SOURCE_DIR}/src/hde/hde32.c
        ${minhook_SOURCE_DIR}/src/hde/hde64.c)
    target_include_directories(mt_minhook SYSTEM PUBLIC ${minhook_SOURCE_DIR}/include)

    # ---- SafetyHook + Zydis (mid-function hooks for wheel telemetry, audio, dashboard) ----
    set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
    set(ZYDIS_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    set(ZYDIS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(safetyhook
        GIT_REPOSITORY https://github.com/cursey/safetyhook.git
        GIT_TAG        c3f3f306a0f12d1811c0b713ad2ed2a8ddc6cf55 # v0.6.9
    )
    FetchContent_MakeAvailable(safetyhook)
endif()

# ---- Warnings ----------------------------------------------------------------
add_library(mt_warnings INTERFACE)
if(MSVC)
    target_compile_options(mt_warnings INTERFACE
        /W4
        /w14242
        /w14254
        /w14263
        /w14265
        /w14287
        /w14296
        /w14311
        /w14545
        /w14546
        /w14547
        /w14549
        /w14555
        /w14826
        /w14905
        /w14906
        /w14928
        /permissive-
        /utf-8
        /Zc:__cplusplus
        /Zc:preprocessor
        $<$<BOOL:${MT_WARNINGS_AS_ERRORS}>:/WX>)
else()
    target_compile_options(mt_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
        -Wshadow
        -Wnull-dereference
        -Wformat=2
        $<$<BOOL:${MT_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

add_library(mt_sanitizers INTERFACE)
if(MT_ENABLE_SANITIZERS AND NOT MSVC)
    target_compile_options(mt_sanitizers INTERFACE
        -fsanitize=address,undefined
        -fno-omit-frame-pointer)
    target_link_options(mt_sanitizers INTERFACE
        -fsanitize=address,undefined
        -fno-omit-frame-pointer)
endif()

# ---- core: pure logic, no Windows / VISE / game memory -----------------------
add_library(mt_core STATIC
    src/core/chassis_physics.cpp
    src/core/config.cpp
    src/core/drivetrain_assist.cpp
    src/core/exhaust_logic.cpp
    src/core/feature_alert.cpp
    src/core/game_text.cpp
    src/core/gear_logic.cpp
    src/core/hud.cpp
    src/core/keyboard.cpp
    src/core/lang.cpp
    src/core/pad.cpp
    src/core/pad_router.cpp
    src/core/pause_menu_logic.cpp
    src/core/player_detect.cpp
    src/core/settings_lang.cpp
    src/core/settings_lang_de.cpp
    src/core/settings_lang_en.cpp
    src/core/settings_lang_es.cpp
    src/core/settings_lang_fr.cpp
    src/core/settings_lang_it.cpp
    src/core/settings_lang_ja.cpp
    src/core/settings_lang_ko.cpp
    src/core/settings_lang_pl.cpp
    src/core/settings_lang_pt.cpp
    src/core/settings_lang_ru.cpp
    src/core/settings_lang_tr.cpp
    src/core/settings_lang_zh.cpp
    src/core/settings_lang_zh_tw.cpp
    src/core/shift_input.cpp
    src/core/sony_hid_parse.cpp
    src/core/telemetry_logic.cpp
    src/core/trigger_haptics.cpp
    src/core/update_compat.cpp
    src/core/vehicle_filter.cpp)
target_include_directories(mt_core PUBLIC src)
target_link_libraries(mt_core PRIVATE mt_warnings mt_sanitizers)

# ---- plugin: the .asi VISE loads ---------------------------------------------
if(WIN32)
    add_library(NativeTransmission MODULE
        src/plugin/plugin_main.cpp
        src/plugin/exhaust_fx.cpp
        src/plugin/host_log.cpp
        src/plugin/game_prompt.cpp
        src/plugin/gearbox_hook.cpp
        src/plugin/hud.cpp
        src/plugin/input_engine_pad.cpp
        src/plugin/input_gameinput.cpp
        src/plugin/input_keyboard.cpp
        src/plugin/input_sdl3.cpp
        src/plugin/mid_hooks.cpp
        src/plugin/native_settings_page.cpp
        src/plugin/pause_menu.cpp
        src/plugin/plugin_state.cpp
        src/plugin/sdl_rumble_bridge.cpp
        src/plugin/wgi_rumble_bridge.cpp
        src/plugin/update_check.cpp
        src/plugin/vehicle_ecs.cpp
        src/plugin/vehicle_probe.cpp)
    target_link_libraries(NativeTransmission PRIVATE mt_core mt_vise_sdk mt_minhook safetyhook::safetyhook mt_warnings winhttp setupapi hid)
    target_compile_definitions(NativeTransmission PRIVATE
        MT_VERSION="${PROJECT_VERSION}"
        WIN32_LEAN_AND_MEAN NOMINMAX)
    set_target_properties(NativeTransmission PROPERTIES
        PREFIX ""
        SUFFIX ".asi")
    if(MSVC)
        # Keep a .pdb for every config so crashes in the runner can be read.
        target_compile_options(NativeTransmission PRIVATE $<$<NOT:$<CONFIG:Debug>>:/Zi>)
        target_link_options(NativeTransmission PRIVATE $<$<NOT:$<CONFIG:Debug>>:/DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF>)
    endif()
endif()

# ---- tests -------------------------------------------------------------------
if(MT_BUILD_TESTS)
    enable_testing()
    # Header only; its own CMakeLists predates CMake 4, so we don't add_subdirectory it.
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG        1da23a3e8119ec5cce4f9388e91b065e20bf06f5 # v2.4.12
        SOURCE_SUBDIR  doctest)
    FetchContent_MakeAvailable(doctest)
    add_library(mt_doctest INTERFACE)
    add_library(doctest::doctest ALIAS mt_doctest)
    target_include_directories(mt_doctest SYSTEM INTERFACE "${doctest_SOURCE_DIR}")
    # Real <ostream> instead of doctest's forward declarations (needed for string_view on MSVC 17.14).
    target_compile_definitions(mt_doctest INTERFACE DOCTEST_CONFIG_USE_STD_HEADERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # doctest 2.4.12 includes <ciso646>, which triggers #warning on libstdc++ 15 under C++20.
        target_compile_options(mt_doctest INTERFACE "-Wno-#warnings")
    endif()

    add_executable(mt_tests
        tests/test_main.cpp
        tests/test_chassis_physics.cpp
        tests/test_config.cpp
        tests/test_drivetrain_suite.cpp
        tests/test_feature_alert.cpp
        tests/test_game_text.cpp
        tests/test_gear_logic.cpp
        tests/test_hud.cpp
        tests/test_keyboard.cpp
        tests/test_lang.cpp
        tests/test_pad.cpp
        tests/test_pad_router.cpp
        tests/test_pause_menu.cpp
        tests/test_player_detect.cpp
        tests/test_shared_state.cpp
        tests/test_shift_input.cpp
        tests/test_sony_hid_parse.cpp
        tests/test_trigger_haptics.cpp
        tests/test_update_compat.cpp
        tests/test_vehicle_filter.cpp)
    target_link_libraries(mt_tests PRIVATE mt_core doctest::doctest mt_warnings mt_sanitizers)
    target_compile_definitions(mt_tests PRIVATE MT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME core COMMAND mt_tests)
endif()
