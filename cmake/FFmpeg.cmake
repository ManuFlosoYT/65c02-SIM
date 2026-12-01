option(ENABLE_FFMPEG "Enable FFmpeg video/audio recording" ON)
set(USE_SYSTEM_FFMPEG "OFF" CACHE STRING "FFmpeg provider on Linux: OFF (embedded BtbN), ON (system pkg-config), AUTO")
set_property(CACHE USE_SYSTEM_FFMPEG PROPERTY STRINGS OFF ON AUTO)

set(FFMPEG_LIBRARIES "")
set(FFMPEG_INCLUDE_DIRS "")
set(FFMPEG_USE_DYNAMIC_LOADER OFF)
set(FFMPEG_EMBEDDED_LINUX_LIBS "")

if(NOT EMSCRIPTEN)
    if(WIN32)
        set(_WIN_MANIFEST_ENTRIES "")
        set(_WIN_MANIFEST_COUNT 0)

        if(ENABLE_FFMPEG)
            if(NOT DEFINED FFMPEG_WIN_URL)
                set(FFMPEG_WIN_URL "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl-shared.zip")
            endif()

            FetchContent_Declare(
                ffmpeg_win
                URL ${FFMPEG_WIN_URL}
            )
            FetchContent_MakeAvailable(ffmpeg_win)

            unset(FFMPEG_INC_DIR CACHE)
            foreach(lib avcodec avformat swscale avutil swresample)
                unset(FFMPEG_${lib}_DLL CACHE)
            endforeach()

            find_path(FFMPEG_INC_DIR libavcodec/avcodec.h
                PATHS ${ffmpeg_win_SOURCE_DIR}
                PATH_SUFFIXES include
                NO_DEFAULT_PATH
                NO_CMAKE_FIND_ROOT_PATH
            )

            if(NOT CMAKE_DLLTOOL)
                find_program(CMAKE_DLLTOOL NAMES x86_64-w64-mingw32ucrt-dlltool x86_64-w64-mingw32-dlltool dlltool)
            endif()
            if(NOT CMAKE_DLLTOOL)
                message(FATAL_ERROR "dlltool not found, required for FFmpeg delay-import libraries")
            endif()

            set(FFMPEG_DELAY_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/delaylibs")
            file(MAKE_DIRECTORY "${FFMPEG_DELAY_DIR}")

            foreach(lib avcodec avformat swscale avutil)
                file(GLOB FFMPEG_${lib}_DEF_LIST "${ffmpeg_win_SOURCE_DIR}/lib/${lib}*.def")
                if(FFMPEG_${lib}_DEF_LIST)
                    list(GET FFMPEG_${lib}_DEF_LIST 0 FFMPEG_${lib}_DEF)
                endif()

                file(GLOB FFMPEG_${lib}_DLL_LIST "${ffmpeg_win_SOURCE_DIR}/bin/${lib}*.dll")
                if(FFMPEG_${lib}_DLL_LIST)
                    list(GET FFMPEG_${lib}_DLL_LIST 0 FFMPEG_${lib}_DLL)
                    set(FFMPEG_${lib}_DLL "${FFMPEG_${lib}_DLL}" CACHE INTERNAL "FFmpeg ${lib} DLL path")
                    set(FFMPEG_${lib}_DLL "${FFMPEG_${lib}_DLL}")
                endif()

                if(FFMPEG_${lib}_DEF)
                    get_filename_component(DLL_FILENAME "${FFMPEG_${lib}_DLL}" NAME)
                    if(NOT DLL_FILENAME)
                        get_filename_component(DEF_BASENAME "${FFMPEG_${lib}_DEF}" NAME_WE)
                        set(DLL_FILENAME "${DEF_BASENAME}.dll")
                    endif()

                    set(DELAY_LIB_PATH "${FFMPEG_DELAY_DIR}/lib${lib}.delay.a")
                    execute_process(
                        COMMAND "${CMAKE_DLLTOOL}" -d "${FFMPEG_${lib}_DEF}" -D "${DLL_FILENAME}" -y "${DELAY_LIB_PATH}"
                        RESULT_VARIABLE DLLTOOL_RES
                    )
                    if(NOT DLLTOOL_RES EQUAL 0)
                        message(FATAL_ERROR "dlltool failed to generate delay library for ${lib}")
                    endif()

                    add_library(FFMPEG::${lib} STATIC IMPORTED)
                    set_target_properties(FFMPEG::${lib} PROPERTIES
                        IMPORTED_LOCATION "${DELAY_LIB_PATH}"
                        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INC_DIR}"
                    )
                    list(APPEND FFMPEG_LIBRARIES FFMPEG::${lib})
                endif()
            endforeach()

            file(GLOB FFMPEG_swresample_DLL_LIST "${ffmpeg_win_SOURCE_DIR}/bin/swresample*.dll")
            if(FFMPEG_swresample_DLL_LIST)
                list(GET FFMPEG_swresample_DLL_LIST 0 FFMPEG_swresample_DLL)
                set(FFMPEG_swresample_DLL "${FFMPEG_swresample_DLL}" CACHE INTERNAL "FFmpeg swresample DLL path")
                set(FFMPEG_swresample_DLL "${FFMPEG_swresample_DLL}")
            endif()

            if(FFMPEG_LIBRARIES)
                list(APPEND FFMPEG_LIBRARIES delayimp)
            endif()

            set(FFMPEG_INCLUDE_DIRS "${FFMPEG_INC_DIR}")

            foreach(_entry_pair
                "avutil:AVUTIL_DLL"
                "swresample:SWRESAMPLE_DLL"
                "swscale:SWSCALE_DLL"
                "avcodec:AVCODEC_DLL"
                "avformat:AVFORMAT_DLL"
            )
                string(REPLACE ":" ";" _pair_parts "${_entry_pair}")
                list(GET _pair_parts 0 _lib_key)
                list(GET _pair_parts 1 _res_name)
                if(FFMPEG_${_lib_key}_DLL)
                    get_filename_component(_dll_filename "${FFMPEG_${_lib_key}_DLL}" NAME)
                    string(APPEND _WIN_MANIFEST_ENTRIES "    {L\"${_res_name}\", L\"${_dll_filename}\"},\n")
                    math(EXPR _WIN_MANIFEST_COUNT "${_WIN_MANIFEST_COUNT} + 1")
                endif()
            endforeach()
        endif()

        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
        file(CONFIGURE
            OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/ffmpeg_win_manifest.h"
            CONTENT "#pragma once\n#include <array>\n#include <utility>\n\nnamespace Frontend::Platform::Detail {\ninline constexpr std::array<std::pair<const wchar_t*, const wchar_t*>, ${_WIN_MANIFEST_COUNT}> kEmbeddedFFmpegDlls = {{\n${_WIN_MANIFEST_ENTRIES}}};\n}  // namespace Frontend::Platform::Detail\n"
            @ONLY
        )
    elseif(UNIX AND NOT APPLE AND ENABLE_FFMPEG)
        set(_USE_SYS_FFMPEG OFF)
        if(USE_SYSTEM_FFMPEG STREQUAL "ON" OR (USE_SYSTEM_FFMPEG STREQUAL "AUTO" AND FETCHCONTENT_FULLY_DISCONNECTED))
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavformat libswscale libavutil)
            set(_USE_SYS_FFMPEG ON)
        elseif(USE_SYSTEM_FFMPEG STREQUAL "AUTO")
            find_package(PkgConfig QUIET)
            if(PKG_CONFIG_FOUND)
                pkg_check_modules(FFMPEG QUIET IMPORTED_TARGET libavcodec libavformat libswscale libavutil)
                if(FFMPEG_FOUND)
                    set(_USE_SYS_FFMPEG ON)
                endif()
            endif()
        endif()

        if(_USE_SYS_FFMPEG)
            set(FFMPEG_LIBRARIES PkgConfig::FFMPEG)
        else()
            if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
                set(_btbn_arch "linuxarm64")
            else()
                set(_btbn_arch "linux64")
            endif()

            FetchContent_Declare(
                ffmpeg_linux
                URL "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-${_btbn_arch}-gpl-shared.tar.xz"
            )
            FetchContent_MakeAvailable(ffmpeg_linux)

            unset(FFMPEG_INC_DIR CACHE)
            find_path(FFMPEG_INC_DIR libavcodec/avcodec.h
                PATHS ${ffmpeg_linux_SOURCE_DIR}
                PATH_SUFFIXES include
                NO_DEFAULT_PATH
                NO_CMAKE_FIND_ROOT_PATH
            )
            if(NOT FFMPEG_INC_DIR)
                message(FATAL_ERROR "Could not locate FFmpeg headers in ${ffmpeg_linux_SOURCE_DIR}")
            endif()

            find_program(_READELF_BIN readelf)

            foreach(lib avutil swresample swscale avcodec avformat)
                file(GLOB _so_candidates "${ffmpeg_linux_SOURCE_DIR}/lib/lib${lib}.so*")
                set(_picked_so "")
                foreach(_cand IN LISTS _so_candidates)
                    if(NOT IS_SYMLINK "${_cand}" AND EXISTS "${_cand}")
                        set(_picked_so "${_cand}")
                        break()
                    endif()
                endforeach()
                if(NOT _picked_so AND _so_candidates)
                    list(GET _so_candidates 0 _picked_so)
                endif()

                if(NOT _picked_so OR NOT EXISTS "${_picked_so}")
                    if(lib STREQUAL "swresample")
                        continue()
                    endif()
                    message(FATAL_ERROR "Could not locate lib${lib}.so in ${ffmpeg_linux_SOURCE_DIR}/lib")
                endif()

                file(REAL_PATH "${_picked_so}" _real_so)
                set(_soname "")
                if(_READELF_BIN)
                    execute_process(
                        COMMAND "${_READELF_BIN}" -d "${_real_so}"
                        OUTPUT_VARIABLE _readelf_out
                        RESULT_VARIABLE _readelf_res
                        ERROR_QUIET
                    )
                    if(_readelf_res EQUAL 0 AND _readelf_out MATCHES "\\(SONAME\\)[^\n]*\\[([^]]+)\\]")
                        set(_soname "${CMAKE_MATCH_1}")
                    endif()
                endif()

                if(NOT _soname)
                    get_filename_component(_so_fname "${_real_so}" NAME)
                    if(_so_fname MATCHES "(lib${lib}\\.so\\.[0-9]+)")
                        set(_soname "${CMAKE_MATCH_1}")
                    else()
                        set(_soname "${_so_fname}")
                    endif()
                endif()

                list(APPEND FFMPEG_EMBEDDED_LINUX_LIBS "${_soname}=${_real_so}")
            endforeach()

            set(FFMPEG_INCLUDE_DIRS "${FFMPEG_INC_DIR}")
            set(FFMPEG_USE_DYNAMIC_LOADER ON)
        endif()
    endif()
endif()
