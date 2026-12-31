include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Disable network updates for FetchContent dependencies" FORCE)

option(BUILD_UNIT_TESTS "Build unit tests" ON)
set(USE_SYSTEM_SDL3 "AUTO" CACHE STRING "SDL3 provider: AUTO, ON, OFF")
set_property(CACHE USE_SYSTEM_SDL3 PROPERTY STRINGS AUTO ON OFF)
set(USE_SYSTEM_OPENSSL "AUTO" CACHE STRING "TLS backend: AUTO (system OpenSSL on Unix, MbedTLS on Windows/fallback), ON (system OpenSSL), OFF (MbedTLS)")
set_property(CACHE USE_SYSTEM_OPENSSL PROPERTY STRINGS AUTO ON OFF)
set(USE_SYSTEM_MINIZ "AUTO" CACHE STRING "miniz provider: AUTO, ON, OFF")
set_property(CACHE USE_SYSTEM_MINIZ PROPERTY STRINGS AUTO ON OFF)
if(WIN32)
    set(_DEFAULT_EMBED_SDK_ZIP ON)
else()
    set(_DEFAULT_EMBED_SDK_ZIP OFF)
endif()
option(EMBED_SDK_ZIP "Embed SDK.zip directly into the executable binary" ${_DEFAULT_EMBED_SDK_ZIP})
option(BUILD_SDK_BUNDLE "Build SDK.zip from source via create-sdk.sh" OFF)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/_flatpak_deps")
    foreach(_dep_pair
        "GOOGLETEST:googletest"
        "SDL3:sdl3"
        "IMGUI:imgui"
        "IMGUIFILEDIALOG:imguifiledialog"
        "IMGUICOLORTEXTEDIT:imguicolortextedit"
        "JSON:json"
        "MINIZ:miniz"
        "ASIO:asio"
        "HTTPLIB:httplib"
    )
        string(REPLACE ":" ";" _dep_parts "${_dep_pair}")
        list(GET _dep_parts 0 _dep_upper)
        list(GET _dep_parts 1 _dep_dir)
        if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_${_dep_upper} AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/_flatpak_deps/${_dep_dir}")
            set(FETCHCONTENT_SOURCE_DIR_${_dep_upper} "${CMAKE_CURRENT_SOURCE_DIR}/_flatpak_deps/${_dep_dir}" CACHE PATH "" FORCE)
        endif()
    endforeach()
endif()

if(WIN32 AND NOT MSVC)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
    set(PKG_CONFIG_EXECUTABLE "" CACHE FILEPATH "Disabled for Windows cross-build" FORCE)
endif()

# ==============================================================================
# Dependency Versions & URLs
# ==============================================================================

# Google Test
set(GTEST_URL "https://github.com/google/googletest/archive/refs/tags/v1.18.0.zip")

# SDL3
set(SDL3_REPO "https://github.com/libsdl-org/SDL.git")
set(SDL3_TAG "release-3.4.20")

# ImGui
set(IMGUI_REPO "https://github.com/ocornut/imgui.git")
set(IMGUI_TAG "v1.93.0")

# ImGuiFileDialog
set(IMGUI_FILE_DIALOG_REPO "https://github.com/aiekick/ImGuiFileDialog.git")
set(IMGUI_FILE_DIALOG_TAG "v0.6.8")

# ImGuiColorTextEdit
set(IMGUI_COLOR_TEXT_EDIT_REPO "https://github.com/BalazsJako/ImGuiColorTextEdit.git")
set(IMGUI_COLOR_TEXT_EDIT_TAG "ca2f9f1462e3b60e56351bc466acda448c5ea50d")

# JSON
set(JSON_URL "https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz")

# MbedTLS
set(MBEDTLS_URL "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.5/mbedtls-3.6.5.tar.bz2")

# Miniz
set(MINIZ_REPO "https://github.com/richgel999/miniz.git")
set(MINIZ_TAG "3.1.2")

# FFmpeg (FFmpeg-Builds / BtbN pinned end-of-month release, retained 2 years)
set(FFMPEG_RELEASE_TAG "autobuild-2026-11-30-12-45")
set(FFMPEG_VERSION_STR "n9.1-7-gb19b76de55")
set(FFMPEG_WIN_URL "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/${FFMPEG_RELEASE_TAG}/ffmpeg-${FFMPEG_VERSION_STR}-win64-gpl-shared-9.1.zip")
set(FFMPEG_WIN_SHA256 "65b78c3dd8e2885e1ac98f8ff39ae04fde4d88e9373fe30f24b87a4644ff3df4")
set(FFMPEG_LINUX64_URL "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/${FFMPEG_RELEASE_TAG}/ffmpeg-${FFMPEG_VERSION_STR}-linux64-gpl-shared-9.1.tar.xz")
set(FFMPEG_LINUX64_SHA256 "85073619134aceab23f39b27e60fc7fed27a59e15b40ad12555b172bf4b595a5")
set(FFMPEG_LINUXARM64_URL "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/${FFMPEG_RELEASE_TAG}/ffmpeg-${FFMPEG_VERSION_STR}-linuxarm64-gpl-shared-9.1.tar.xz")
set(FFMPEG_LINUXARM64_SHA256 "f7eafbd3f87f37ebf07e4185c1e69132476eb9f9640d36873f999307ad0be32a")

# ASIO
set(ASIO_URL "https://github.com/chriskohlhoff/asio/archive/refs/tags/asio-1-39-0.tar.gz")

# cpp-httplib
set(HTTPLIB_REPO "https://github.com/yhirose/cpp-httplib.git")
set(HTTPLIB_TAG "v0.66.0")


# LLVM-MOS SDK
set(LLVM_MOS_TAG "v23.4.0")
if(WIN32)
    set(LLVM_MOS_URL "https://github.com/llvm-mos/llvm-mos-sdk/releases/download/${LLVM_MOS_TAG}/llvm-mos-windows.7z")
else()
    set(LLVM_MOS_URL "https://github.com/llvm-mos/llvm-mos-sdk/releases/download/${LLVM_MOS_TAG}/llvm-mos-linux.tar.xz")
endif()

# ==============================================================================

set(DEPS_VERSION_STAMP "${GTEST_URL}|${SDL3_TAG}|${IMGUI_TAG}|${IMGUI_FILE_DIALOG_TAG}|${IMGUI_COLOR_TEXT_EDIT_TAG}|${JSON_URL}|${MBEDTLS_URL}|${MINIZ_TAG}|${FFMPEG_RELEASE_TAG}|${ASIO_URL}|${HTTPLIB_TAG}|${LLVM_MOS_TAG}")
if(NOT FETCHCONTENT_FULLY_DISCONNECTED AND NOT "${LAST_DEPS_VERSION_STAMP}" STREQUAL "${DEPS_VERSION_STAMP}")
    message(STATUS "Dependency versions changed; enabling FetchContent updates for this configure...")
    set(FETCHCONTENT_UPDATES_DISCONNECTED OFF CACHE BOOL "Disable network updates for FetchContent dependencies" FORCE)
endif()

# Google Test
if(BUILD_UNIT_TESTS)
    FetchContent_Declare(
        googletest
        URL ${GTEST_URL}
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    if(WIN32)
        target_compile_definitions(gtest PUBLIC GTEST_API_=)
    endif()
endif()

# SDL3
if(USE_SYSTEM_SDL3 STREQUAL "AUTO")
    find_package(SDL3 QUIET CONFIG)
elseif(USE_SYSTEM_SDL3)
    find_package(SDL3 REQUIRED CONFIG)
endif()

if(NOT SDL3_FOUND)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDL_VIDEO ON CACHE BOOL "" FORCE)
    set(SDL_AUDIO ON CACHE BOOL "" FORCE)
    set(SDL_OPENGL ON CACHE BOOL "" FORCE)
    set(SDL_X11 ON CACHE BOOL "" FORCE)
    set(SDL_WAYLAND ON CACHE BOOL "" FORCE)
    set(SDL_PIPEWIRE ON CACHE BOOL "" FORCE)
    set(SDL_PULSEAUDIO ON CACHE BOOL "" FORCE)
    set(SDL_ALSA ON CACHE BOOL "" FORCE)
    set(SDL_RENDER OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_KMSDRM OFF CACHE BOOL "" FORCE)
    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
    set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)
    set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
    set(SDL_POWER OFF CACHE BOOL "" FORCE)
    set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
    set(SDL_TRAY OFF CACHE BOOL "" FORCE)
    set(SDL_DBUS OFF CACHE BOOL "" FORCE)
    set(SDL_IBUS OFF CACHE BOOL "" FORCE)
    set(SDL_LIBUDEV OFF CACHE BOOL "" FORCE)
    set(SDL_FRIBIDI OFF CACHE BOOL "" FORCE)
    set(SDL_LIBTHAI OFF CACHE BOOL "" FORCE)
    set(SDL_LIBURING OFF CACHE BOOL "" FORCE)
    set(SDL_JACK OFF CACHE BOOL "" FORCE)
    set(SDL_SNDIO OFF CACHE BOOL "" FORCE)
    set(SDL_OSS OFF CACHE BOOL "" FORCE)
    set(SDL_DISKAUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "" FORCE)
    set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
    set(SDL_X11_XDBE OFF CACHE BOOL "" FORCE)
    set(SDL_X11_XSHAPE OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        SDL3
        GIT_REPOSITORY ${SDL3_REPO}
        GIT_TAG ${SDL3_TAG}
    )
    set(CMAKE_WARN_DEPRECATED OFF)
    set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
    FetchContent_MakeAvailable(SDL3)
    set(CMAKE_DISABLE_PRECOMPILE_HEADERS OFF)
    set(CMAKE_WARN_DEPRECATED ON)

    if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
        get_directory_property(_sdl3_x11 DIRECTORY "${sdl3_SOURCE_DIR}" DEFINITION SDL_VIDEO_DRIVER_X11)
        get_directory_property(_sdl3_wayland DIRECTORY "${sdl3_SOURCE_DIR}" DEFINITION SDL_VIDEO_DRIVER_WAYLAND)
        if(NOT _sdl3_x11 AND NOT _sdl3_wayland)
            message(FATAL_ERROR
                "SDL3 built without X11 or Wayland video support. "
                "Install system SDL3 (e.g. 'SDL3-devel' on Fedora, 'libsdl3-dev' on Debian/Ubuntu, 'sdl3' on Arch) "
                "or minimal X11/Wayland dev packages (e.g. libX11-devel libXext-devel libXrandr-devel libXfixes-devel "
                "libXi-devel libXcursor-devel wayland-devel libxkbcommon-devel)."
            )
        endif()
    endif()
endif()

# ImGui
FetchContent_Declare(
    imgui
    GIT_REPOSITORY ${IMGUI_REPO}
    GIT_TAG ${IMGUI_TAG}
)
FetchContent_MakeAvailable(imgui)

# ImGuiFileDialog
FetchContent_Declare(
    ImGuiFileDialog
    GIT_REPOSITORY ${IMGUI_FILE_DIALOG_REPO}
    GIT_TAG ${IMGUI_FILE_DIALOG_TAG}
    PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_imguifiledialog.cmake
)
if(DEFINED FETCHCONTENT_SOURCE_DIR_IMGUIFILEDIALOG AND EXISTS "${FETCHCONTENT_SOURCE_DIR_IMGUIFILEDIALOG}")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_imguifiledialog.cmake"
        WORKING_DIRECTORY "${FETCHCONTENT_SOURCE_DIR_IMGUIFILEDIALOG}"
    )
endif()
FetchContent_MakeAvailable(ImGuiFileDialog)
if(TARGET ImGuiFileDialog)
    target_include_directories(ImGuiFileDialog PUBLIC ${imgui_SOURCE_DIR})
    set_target_properties(ImGuiFileDialog PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

# ImGuiColorTextEdit
FetchContent_Declare(
    ImGuiColorTextEdit
    GIT_REPOSITORY ${IMGUI_COLOR_TEXT_EDIT_REPO}
    GIT_TAG ${IMGUI_COLOR_TEXT_EDIT_TAG}
    PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_imguicolortextedit.cmake
)
if(DEFINED FETCHCONTENT_SOURCE_DIR_IMGUICOLORTEXTEDIT AND EXISTS "${FETCHCONTENT_SOURCE_DIR_IMGUICOLORTEXTEDIT}")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_imguicolortextedit.cmake"
        WORKING_DIRECTORY "${FETCHCONTENT_SOURCE_DIR_IMGUICOLORTEXTEDIT}"
    )
endif()
FetchContent_MakeAvailable(ImGuiColorTextEdit)

# JSON
FetchContent_Declare(
    json
    URL ${JSON_URL}
)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(json)

# Miniz
set(_USE_SYSTEM_MINIZ OFF)
if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND (USE_SYSTEM_MINIZ STREQUAL "AUTO" OR USE_SYSTEM_MINIZ STREQUAL "ON"))
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(MINIZ QUIET IMPORTED_TARGET miniz)
    endif()
    if(MINIZ_FOUND)
        if(NOT TARGET miniz)
            add_library(miniz INTERFACE)
            target_link_libraries(miniz INTERFACE PkgConfig::MINIZ)
        endif()
        set(miniz_SOURCE_DIR "")
        set(_USE_SYSTEM_MINIZ ON)
    else()
        find_package(miniz QUIET CONFIG)
        if(miniz_FOUND)
            if(NOT TARGET miniz AND TARGET miniz::miniz)
                add_library(miniz INTERFACE)
                target_link_libraries(miniz INTERFACE miniz::miniz)
            endif()
            set(miniz_SOURCE_DIR "")
            set(_USE_SYSTEM_MINIZ ON)
        elseif(USE_SYSTEM_MINIZ STREQUAL "ON")
            message(FATAL_ERROR "USE_SYSTEM_MINIZ=ON but system miniz was not found via pkg-config or CMake config.")
        endif()
    endif()
endif()

if(NOT _USE_SYSTEM_MINIZ)
    FetchContent_Declare(
        miniz
        GIT_REPOSITORY ${MINIZ_REPO}
        GIT_TAG ${MINIZ_TAG}
    )
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(miniz)
    if(TARGET miniz)
        target_compile_options(miniz PRIVATE $<$<AND:$<CONFIG:Release>,$<C_COMPILER_ID:GNU,Clang>>:-Os>)
    endif()
endif()

# TLS & FFmpeg (non-WASM)
if(NOT EMSCRIPTEN)
    set(_USE_OPENSSL_TLS OFF)
    if(USE_SYSTEM_OPENSSL STREQUAL "ON")
        find_package(OpenSSL REQUIRED)
        set(_USE_OPENSSL_TLS ON)
    elseif(USE_SYSTEM_OPENSSL STREQUAL "AUTO" AND NOT WIN32)
        find_package(OpenSSL QUIET)
        if(OpenSSL_FOUND)
            set(_USE_OPENSSL_TLS ON)
        elseif(FETCHCONTENT_FULLY_DISCONNECTED)
            find_package(OpenSSL REQUIRED)
            set(_USE_OPENSSL_TLS ON)
        endif()
    endif()

    if(NOT _USE_OPENSSL_TLS)
        set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
        set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
        set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
        set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
        set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            mbedtls
            URL ${MBEDTLS_URL}
        )
        set(CMAKE_WARN_DEPRECATED OFF)
        FetchContent_MakeAvailable(mbedtls)
        set(CMAKE_WARN_DEPRECATED ON)
    endif()

    include(cmake/FFmpeg.cmake)
endif()

# ASIO
FetchContent_Declare(
    asio
    URL ${ASIO_URL}
)
FetchContent_MakeAvailable(asio)

# cpp-httplib
FetchContent_Declare(
    httplib
    GIT_REPOSITORY ${HTTPLIB_REPO}
    GIT_TAG ${HTTPLIB_TAG}
)
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_MBEDTLS_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_WOLFSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_INSTALL OFF CACHE BOOL "" FORCE)
if(WIN32)
    set(HTTPLIB_USE_NON_BLOCKING_GETADDRINFO OFF CACHE BOOL "" FORCE)
endif()
FetchContent_MakeAvailable(httplib)
if(TARGET httplib AND NOT EMSCRIPTEN)
    if(_USE_OPENSSL_TLS)
        target_compile_definitions(httplib INTERFACE CPPHTTPLIB_OPENSSL_SUPPORT)
        target_link_libraries(httplib INTERFACE OpenSSL::SSL OpenSSL::Crypto)
    else()
        target_compile_definitions(httplib INTERFACE CPPHTTPLIB_MBEDTLS_SUPPORT)
        target_link_libraries(httplib INTERFACE mbedtls mbedx509 mbedcrypto)
    endif()
endif()


# LLVM-MOS SDK
if(NOT EMSCRIPTEN)
    set(LLVM_MOS_HINTS
        ENV LLVM_MOS_DIR
        ENV LLVM_MOS_ROOT
        "${CMAKE_CURRENT_SOURCE_DIR}/build/llvm_mos/llvm-mos/bin"
        "${CMAKE_CURRENT_SOURCE_DIR}/output/toolchain/bin"
    )
    if(DEFINED ENV{MOS_CLANG} AND EXISTS "$ENV{MOS_CLANG}")
        get_filename_component(_env_mos_bin_dir "$ENV{MOS_CLANG}" DIRECTORY)
        list(PREPEND LLVM_MOS_HINTS "${_env_mos_bin_dir}")
    endif()
    if(MOS_CLANG AND EXISTS "${MOS_CLANG}")
        get_filename_component(_arg_mos_bin_dir "${MOS_CLANG}" DIRECTORY)
        list(PREPEND LLVM_MOS_HINTS "${_arg_mos_bin_dir}")
    endif()
    if(LLVM_MOS_DIR)
        list(PREPEND LLVM_MOS_HINTS "${LLVM_MOS_DIR}" "${LLVM_MOS_DIR}/bin")
    endif()
    find_program(SYSTEM_MOS_CLANG mos-common-clang HINTS ${LLVM_MOS_HINTS} PATH_SUFFIXES bin)
    if(NOT SYSTEM_MOS_CLANG)
        find_program(SYSTEM_MOS_CLANG mos-clang HINTS ${LLVM_MOS_HINTS} PATH_SUFFIXES bin)
    endif()

    if(SYSTEM_MOS_CLANG)
        message(STATUS "Found LLVM-MOS compiler: ${SYSTEM_MOS_CLANG}")
        get_filename_component(MOS_BIN_DIR "${SYSTEM_MOS_CLANG}" DIRECTORY)
        get_filename_component(LLVM_MOS_ROOT "${MOS_BIN_DIR}" DIRECTORY)
    else()
        FetchContent_Declare(
            llvm_mos
            URL ${LLVM_MOS_URL}
        )
        FetchContent_MakeAvailable(llvm_mos)
        find_program(SYSTEM_MOS_CLANG
            NAMES mos-common-clang mos-clang
            HINTS "${llvm_mos_SOURCE_DIR}" "${llvm_mos_SOURCE_DIR}/llvm-mos"
            PATH_SUFFIXES bin
            NO_DEFAULT_PATH
        )
        if(SYSTEM_MOS_CLANG)
            message(STATUS "Found fetched LLVM-MOS compiler: ${SYSTEM_MOS_CLANG}")
            get_filename_component(MOS_BIN_DIR "${SYSTEM_MOS_CLANG}" DIRECTORY)
            get_filename_component(LLVM_MOS_ROOT "${MOS_BIN_DIR}" DIRECTORY)
        else()
            if(EXISTS "${llvm_mos_SOURCE_DIR}/llvm-mos/bin")
                set(LLVM_MOS_ROOT "${llvm_mos_SOURCE_DIR}/llvm-mos")
            else()
                set(LLVM_MOS_ROOT "${llvm_mos_SOURCE_DIR}")
            endif()
            set(MOS_BIN_DIR "${LLVM_MOS_ROOT}/bin")
            if(EXISTS "${MOS_BIN_DIR}/mos-common-clang${CMAKE_EXECUTABLE_SUFFIX}")
                set(SYSTEM_MOS_CLANG "${MOS_BIN_DIR}/mos-common-clang${CMAKE_EXECUTABLE_SUFFIX}" CACHE FILEPATH "Path to LLVM-MOS compiler" FORCE)
            elseif(EXISTS "${MOS_BIN_DIR}/mos-clang${CMAKE_EXECUTABLE_SUFFIX}")
                set(SYSTEM_MOS_CLANG "${MOS_BIN_DIR}/mos-clang${CMAKE_EXECUTABLE_SUFFIX}" CACHE FILEPATH "Path to LLVM-MOS compiler" FORCE)
            endif()
        endif()
    endif()

    if(SYSTEM_MOS_CLANG)
        set(MOS_CLANG "${SYSTEM_MOS_CLANG}")
    endif()
endif()

if(WIN32 AND NOT MSVC)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
endif()

set(LAST_DEPS_VERSION_STAMP "${DEPS_VERSION_STAMP}" CACHE INTERNAL "Last configured dependency version stamp")
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Disable network updates for FetchContent dependencies" FORCE)
