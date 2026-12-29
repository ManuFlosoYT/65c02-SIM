set(EMBED_RESOURCE_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_resource.py")

function(target_embed_resource TARGET_NAME)
    cmake_parse_arguments(ARG "" "OUTPUT;OUTPUT_CPP;COMMENT" "ARGS;DEPENDS" ${ARGN})
    get_filename_component(OUT_DIR "${ARG_OUTPUT}" DIRECTORY)
    set(ALL_OUTPUTS "${ARG_OUTPUT}")
    set(EXTRA_ARGS "")
    if(ARG_OUTPUT_CPP)
        list(APPEND ALL_OUTPUTS "${ARG_OUTPUT_CPP}")
        list(APPEND EXTRA_ARGS --output-cpp "${ARG_OUTPUT_CPP}")
    endif()

    add_custom_command(
        OUTPUT ${ALL_OUTPUTS}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OUT_DIR}"
        COMMAND python3 "${EMBED_RESOURCE_SCRIPT}" ${ARG_ARGS} --output "${ARG_OUTPUT}" ${EXTRA_ARGS}
        DEPENDS "${EMBED_RESOURCE_SCRIPT}" ${ARG_DEPENDS}
        COMMENT "${ARG_COMMENT}"
        VERBATIM
    )

    if(NOT "${TARGET_NAME}" STREQUAL "")
        add_custom_target(${TARGET_NAME} DEPENDS ${ALL_OUTPUTS})
    endif()
endfunction()

# LLVM-MOS Toolchain & Resources Embedding
if(NOT EMSCRIPTEN)
    set(EMBEDDED_LLVM_MOS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_llvm_mos.h")
    set(EMBEDDED_LLVM_MOS_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_llvm_mos.cpp")
    file(GLOB_RECURSE EMBEDDED_LIBS_DEPS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sdk/src/Libs/*" "${CMAKE_CURRENT_SOURCE_DIR}/sdk/microdos/Libs/*")

    target_embed_resource(embedded_compilers
        OUTPUT "${EMBEDDED_LLVM_MOS_H}"
        OUTPUT_CPP "${EMBEDDED_LLVM_MOS_CPP}"
        ARGS --mode vfs
             --llvm-mos-root "${LLVM_MOS_ROOT}"
             --linker-dir "${CMAKE_CURRENT_SOURCE_DIR}/sdk/linker"
             --libs-dir "${CMAKE_CURRENT_SOURCE_DIR}/sdk/src/Libs"
             --microdos-libs-dir "${CMAKE_CURRENT_SOURCE_DIR}/sdk/microdos/Libs"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sdk/linker/link.ld"
                "${CMAKE_CURRENT_SOURCE_DIR}/sdk/linker/bios.s"
                ${EMBEDDED_LIBS_DEPS}
        COMMENT "Generating embedded LLVM-MOS VFS sources (embedded_llvm_mos.h/.cpp)"
    )
endif()

# CRT Shaders
set(CRT_VERT "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GUI/Video/crt.vert")
set(CRT_FRAG "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GUI/Video/crt.frag")
set(CRT_SHADERS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/CRTShaders.h")

target_embed_resource(crt_shaders
    OUTPUT "${CRT_SHADERS_H}"
    ARGS --mode shaders --vert "${CRT_VERT}" --frag "${CRT_FRAG}"
    DEPENDS "${CRT_VERT}" "${CRT_FRAG}"
    COMMENT "Embedding CRT shaders into CRTShaders.h"
)

# App Icon Generation
set(ICON_SVG "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Assets/65c02-sim.svg")
set(ICON_PNG "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Assets/65c02-sim.png")
set(ICON_ICO "${CMAKE_CURRENT_BINARY_DIR}/generated/65c02-sim.ico")
set(ICON_PIXELS_H "${CMAKE_CURRENT_BINARY_DIR}/generated/IconPixels.h")
set(ICON_RESOURCE_RC "${CMAKE_CURRENT_BINARY_DIR}/generated/resource.rc")

target_embed_resource(""
    OUTPUT "${ICON_PIXELS_H}"
    ARGS --mode icon --input "${ICON_PNG}"
    DEPENDS "${ICON_PNG}"
    COMMENT "Generating SDL3 icon pixel header"
)

if(WIN32)
    target_embed_resource(""
        OUTPUT "${ICON_ICO}"
        ARGS --mode ico --input "${ICON_PNG}"
        DEPENDS "${ICON_PNG}"
        COMMENT "Generating Windows ICO from PNG"
    )

    set(RC_FFMPEG_COMMANDS "")
    set(RC_FFMPEG_DEPENDS "")
    if(FFMPEG_avutil_DLL AND FFMPEG_swscale_DLL AND FFMPEG_avcodec_DLL AND FFMPEG_avformat_DLL)
        set(RC_FFMPEG_COMMANDS
            COMMAND ${CMAKE_COMMAND} -E echo "AVUTIL_DLL RCDATA \"${FFMPEG_avutil_DLL}\"" >> "${ICON_RESOURCE_RC}"
        )
        set(RC_FFMPEG_DEPENDS
            "${FFMPEG_avutil_DLL}"
        )
        if(FFMPEG_swresample_DLL)
            list(APPEND RC_FFMPEG_COMMANDS
                COMMAND ${CMAKE_COMMAND} -E echo "SWRESAMPLE_DLL RCDATA \"${FFMPEG_swresample_DLL}\"" >> "${ICON_RESOURCE_RC}"
            )
            list(APPEND RC_FFMPEG_DEPENDS "${FFMPEG_swresample_DLL}")
        endif()
        list(APPEND RC_FFMPEG_COMMANDS
            COMMAND ${CMAKE_COMMAND} -E echo "SWSCALE_DLL RCDATA \"${FFMPEG_swscale_DLL}\"" >> "${ICON_RESOURCE_RC}"
            COMMAND ${CMAKE_COMMAND} -E echo "AVCODEC_DLL RCDATA \"${FFMPEG_avcodec_DLL}\"" >> "${ICON_RESOURCE_RC}"
            COMMAND ${CMAKE_COMMAND} -E echo "AVFORMAT_DLL RCDATA \"${FFMPEG_avformat_DLL}\"" >> "${ICON_RESOURCE_RC}"
        )
        list(APPEND RC_FFMPEG_DEPENDS
            "${FFMPEG_swscale_DLL}"
            "${FFMPEG_avcodec_DLL}"
            "${FFMPEG_avformat_DLL}"
        )
    endif()

    add_custom_command(
        OUTPUT "${ICON_RESOURCE_RC}"
        COMMAND ${CMAKE_COMMAND} -E echo "IDI_ICON1 ICON DISCARDABLE \"${ICON_ICO}\"" > "${ICON_RESOURCE_RC}"
        ${RC_FFMPEG_COMMANDS}
        DEPENDS "${ICON_ICO}" ${RC_FFMPEG_DEPENDS}
        COMMENT "Generating Windows resource file"
        VERBATIM
    )
    add_custom_target(app_icons DEPENDS "${ICON_PIXELS_H}" "${ICON_RESOURCE_RC}")
else()
    add_custom_target(app_icons DEPENDS "${ICON_PIXELS_H}" "${ICON_PNG}")
endif()

if(NOT EMSCRIPTEN AND ENABLE_FFMPEG AND FFMPEG_USE_DYNAMIC_LOADER AND FFMPEG_EMBEDDED_LINUX_LIBS)
    set(_FFMPEG_EMBED_DEPS "")
    foreach(_lib_spec IN LISTS FFMPEG_EMBEDDED_LINUX_LIBS)
        string(REGEX REPLACE "^[^=]+=" "" _lib_path "${_lib_spec}")
        list(APPEND _FFMPEG_EMBED_DEPS "${_lib_path}")
    endforeach()
    set(EMBEDDED_FFMPEG_LINUX_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_ffmpeg_linux.cpp")
    target_embed_resource(embedded_ffmpeg_bundle
        OUTPUT "${EMBEDDED_FFMPEG_LINUX_CPP}"
        ARGS --mode ffmpeg_bundle --libs ${FFMPEG_EMBEDDED_LINUX_LIBS}
        DEPENDS ${_FFMPEG_EMBED_DEPS}
        COMMENT "Embedding compressed FFmpeg shared libraries"
    )
endif()

# SDK Embedding
if(NOT EMSCRIPTEN)
    set(SDK_ZIP "${CMAKE_CURRENT_SOURCE_DIR}/SDK.zip")
    set(SDK_ZIP_H "${CMAKE_CURRENT_BINARY_DIR}/generated/sdk_zip.h")
    set(SDK_ZIP_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/sdk_zip.cpp")
    set(SDK_EMBED_ARGS --mode binary --input "${SDK_ZIP}" --var "GetSdkZipData")

    if(EXISTS "${SDK_ZIP}")
        file(SHA256 "${SDK_ZIP}" SDK_ZIP_EXPECTED_SHA256)
    else()
        set(SDK_ZIP_EXPECTED_SHA256 "")
    endif()

    if(BUILD_SDK_BUNDLE)
        if(NOT SYSTEM_MOS_CLANG OR NOT MOS_BIN_DIR)
            message(FATAL_ERROR "BUILD_SDK_BUNDLE=ON requires LLVM-MOS compiler (SYSTEM_MOS_CLANG / MOS_BIN_DIR).")
        endif()

        include(${CMAKE_CURRENT_LIST_DIR}/MinimalNSFRunnerSources.cmake)
        add_executable(nsf_runner ${MINIMAL_NSF_RUNNER_SOURCES})
        configure_minimal_nsf_runner_target(nsf_runner)

        file(GLOB SDK_BUNDLE_FLAT_DEPS CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/scripts/*.sh"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/linker/*.ld"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/linker/*.s"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/src/*.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/src/*.s"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/microdos/Apps/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/microdos/System/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/msbasic/*.s"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/msbasic/*.cfg"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/msbasic/make.sh"
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/scripting/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/midi/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/nsf/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/vram/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/microDOS/strings.txt"
        )
        file(GLOB_RECURSE SDK_BUNDLE_RECURSIVE_DEPS CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/sdk/microdos/src/*"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.act"
        )

        add_custom_command(
            OUTPUT "${SDK_ZIP}"
            COMMAND ${CMAKE_COMMAND} -E env
                "PATH=${MOS_BIN_DIR}:$ENV{PATH}"
                "MOS_CLANG=${SYSTEM_MOS_CLANG}"
                "SIM_65C02_BIN=$<TARGET_FILE:nsf_runner>"
                bash "${CMAKE_CURRENT_SOURCE_DIR}/sdk/scripts/create-sdk.sh"
            DEPENDS nsf_runner ${EMBEDDED_LIBS_DEPS} ${SDK_BUNDLE_FLAT_DEPS} ${SDK_BUNDLE_RECURSIVE_DEPS}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            COMMENT "Building SDK.zip from source via create-sdk.sh"
            VERBATIM
        )
    endif()

    if(EMBED_SDK_ZIP)
        if(BUILD_SDK_BUNDLE)
            target_embed_resource(sdk_resource
                OUTPUT "${SDK_ZIP_H}"
                OUTPUT_CPP "${SDK_ZIP_CPP}"
                ARGS ${SDK_EMBED_ARGS}
                DEPENDS "${SDK_ZIP}"
                COMMENT "Embedding SDK.zip"
            )
        else()
            target_embed_resource(sdk_resource
                OUTPUT "${SDK_ZIP_H}"
                OUTPUT_CPP "${SDK_ZIP_CPP}"
                ARGS ${SDK_EMBED_ARGS}
                COMMENT "Embedding SDK.zip (if found)"
            )
        endif()
    else()
        get_filename_component(_SDK_GEN_DIR "${SDK_ZIP_H}" DIRECTORY)
        file(MAKE_DIRECTORY "${_SDK_GEN_DIR}")
        file(CONFIGURE
            OUTPUT "${SDK_ZIP_H}"
            CONTENT "#pragma once\n#include <cstdint>\n#include <span>\nstd::span<const uint8_t> GetSdkZipData() noexcept;\n"
            @ONLY
        )
        file(CONFIGURE
            OUTPUT "${SDK_ZIP_CPP}"
            CONTENT "#include \"sdk_zip.h\"\nstd::span<const uint8_t> GetSdkZipData() noexcept { return {}; }\n"
            @ONLY
        )
        if(BUILD_SDK_BUNDLE)
            add_custom_target(sdk_resource DEPENDS "${SDK_ZIP}")
        else()
            add_custom_target(sdk_resource)
        endif()
    endif()
endif()

set(CASCADIA_MONO_BASE85 "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Assets/CascadiaMono.base85")
set(CASCADIA_MONO_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/CascadiaMono.cpp")

target_embed_resource(cascadia_mono
    OUTPUT "${CASCADIA_MONO_CPP}"
    ARGS --mode cascadia --input "${CASCADIA_MONO_BASE85}"
    DEPENDS "${CASCADIA_MONO_BASE85}"
    COMMENT "Generating CascadiaMono.cpp from base85"
)

set(SID_WAVETABLES_BIN "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Audio/SIDWaveTables.bin")
set(SID_WAVETABLES_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/SIDWaveTables.cpp")

target_embed_resource(sid_wavetables
    OUTPUT "${SID_WAVETABLES_CPP}"
    ARGS --mode sid_wavetables --input "${SID_WAVETABLES_BIN}"
    DEPENDS "${SID_WAVETABLES_BIN}"
    COMMENT "Generating SIDWaveTables.cpp from binary"
)

if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    set(METAINFO_XML_IN "${CMAKE_CURRENT_SOURCE_DIR}/flatpak/dev.manufloso.sim_65c02.metainfo.xml")
    set(METAINFO_XML_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/dev.manufloso.sim_65c02.metainfo.xml")

    target_embed_resource(app_metainfo
        OUTPUT "${METAINFO_XML_OUT}"
        ARGS --mode metainfo --input "${METAINFO_XML_IN}" --version "${GIT_VERSION}"
        DEPENDS "${METAINFO_XML_IN}"
        COMMENT "Generating AppStream metainfo with release version ${GIT_VERSION}"
    )
endif()
