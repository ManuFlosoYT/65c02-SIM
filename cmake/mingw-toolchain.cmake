set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)

if(NOT CMAKE_C_COMPILER)
    find_program(_MINGW_CC NAMES
        x86_64-w64-mingw32ucrt-gcc
        x86_64-w64-mingw32-gcc-posix
        x86_64-w64-mingw32-gcc
    )
    if(NOT _MINGW_CC)
        message(FATAL_ERROR "MinGW C compiler not found (tried x86_64-w64-mingw32ucrt-gcc, x86_64-w64-mingw32-gcc-posix, x86_64-w64-mingw32-gcc)")
    endif()
    set(CMAKE_C_COMPILER "${_MINGW_CC}")
endif()

if(NOT CMAKE_CXX_COMPILER)
    string(REGEX REPLACE "-gcc([^/]*)$" "-g++\\1" _MINGW_CXX "${CMAKE_C_COMPILER}")
    set(CMAKE_CXX_COMPILER "${_MINGW_CXX}")
endif()

if(NOT CMAKE_RC_COMPILER)
    string(REGEX REPLACE "-gcc[^/]*$" "-windres" _MINGW_RC "${CMAKE_C_COMPILER}")
    if(NOT EXISTS "${_MINGW_RC}")
        find_program(_MINGW_RC NAMES x86_64-w64-mingw32ucrt-windres x86_64-w64-mingw32-windres)
    endif()
    if(_MINGW_RC)
        set(CMAKE_RC_COMPILER "${_MINGW_RC}")
    endif()
endif()

if(NOT CMAKE_FIND_ROOT_PATH)
    execute_process(
        COMMAND "${CMAKE_C_COMPILER}" -print-sysroot
        OUTPUT_VARIABLE _MINGW_SYSROOT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(_MINGW_SYSROOT AND NOT _MINGW_SYSROOT STREQUAL "/")
        if(EXISTS "${_MINGW_SYSROOT}/mingw")
            set(CMAKE_FIND_ROOT_PATH "${_MINGW_SYSROOT}/mingw")
        elseif(EXISTS "${_MINGW_SYSROOT}")
            set(CMAKE_FIND_ROOT_PATH "${_MINGW_SYSROOT}")
        endif()
    endif()
    if(NOT CMAKE_FIND_ROOT_PATH)
        foreach(_candidate
            /usr/x86_64-w64-mingw32ucrt/sys-root/mingw
            /usr/x86_64-w64-mingw32/sys-root/mingw
            /usr/x86_64-w64-mingw32
        )
            if(EXISTS "${_candidate}")
                set(CMAKE_FIND_ROOT_PATH "${_candidate}")
                break()
            endif()
        endforeach()
    endif()
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# Sabotage host pkg-config to prevent host path leakage
set(ENV{PKG_CONFIG_LIBDIR} "")
set(ENV{PKG_CONFIG_PATH} "")
set(ENV{PKG_CONFIG_SYSROOT_DIR} ${CMAKE_FIND_ROOT_PATH})
