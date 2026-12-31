# ImGui Library Target
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC 
    ${imgui_SOURCE_DIR} 
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC SDL3::SDL3)
target_compile_options(imgui_lib PRIVATE
    $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:GNU,Clang>>:-Os>
)
if(UNIX AND NOT EMSCRIPTEN)
    target_link_libraries(imgui_lib PUBLIC ${CMAKE_DL_LIBS})
endif()

# Main Frontend Executable
file(GLOB_RECURSE FRONTEND_SOURCES CONFIGURE_DEPENDS
    "src/Frontend/*.cpp"
    "src/Frontend/*.h"
)
list(FILTER FRONTEND_SOURCES EXCLUDE REGEX ".*_(Win32|Posix|Linux|Wasm|Default|Dynamic|Direct|Stub|Cli)\\.cpp$")
list(FILTER FRONTEND_SOURCES EXCLUDE REGEX ".*FFmpegEncoder\\.cpp$")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(
        "${imguifiledialog_SOURCE_DIR}/ImGuiFileDialog.cpp"
        "${imguicolortextedit_SOURCE_DIR}/TextEditor.cpp"
        PROPERTIES
            COMPILE_OPTIONS "$<$<CONFIG:Release>:-Os>"
            SKIP_PRECOMPILE_HEADERS ON
    )
endif()

if(EMSCRIPTEN)
    list(FILTER FRONTEND_SOURCES EXCLUDE REGEX ".*/Frontend/Compiler/.*\\.cpp$")
endif()

if(WIN32)
    add_executable(SIM_65C02 WIN32
        ${FRONTEND_SOURCES}
        "${ICON_RESOURCE_RC}"
        "${SDK_ZIP_H}"
        ${imguifiledialog_SOURCE_DIR}/ImGuiFileDialog.cpp
        ${imguicolortextedit_SOURCE_DIR}/TextEditor.cpp
    )
    target_link_options(SIM_65C02 PRIVATE 
        -static 
        -static-libgcc 
        -static-libstdc++ 
        -Wl,--stack,8388608
    )
    
    target_link_libraries(SIM_65C02 PRIVATE 
        65c02_core 
        imgui_lib 
        mingw32 
        SDL3::SDL3 
        nlohmann_json::nlohmann_json
        httplib::httplib
        ws2_32  
        crypt32 
        pathcch
        ${FFMPEG_LIBRARIES}
    )
else()
    add_executable(SIM_65C02 
        ${FRONTEND_SOURCES}
        "${SDK_ZIP_H}"
        ${imguifiledialog_SOURCE_DIR}/ImGuiFileDialog.cpp
        ${imguicolortextedit_SOURCE_DIR}/TextEditor.cpp
    )
    if(STATIC_LIBSTDCXX AND HAVE_STATIC_LIBSTDCXX)
        target_link_options(SIM_65C02 PRIVATE
            -static-libgcc
            -static-libstdc++
        )
    endif()
    
    target_link_libraries(SIM_65C02 PRIVATE 
        65c02_core 
        imgui_lib 
        SDL3::SDL3 
        nlohmann_json::nlohmann_json
        httplib::httplib
        ${FFMPEG_LIBRARIES}
    )
endif()

if(EMSCRIPTEN)
    target_link_options(SIM_65C02 PRIVATE 
        "-sUSE_SDL=3"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sGROWABLE_ARRAYBUFFERS=0"
        "-sINITIAL_MEMORY=67108864"
        "-sMAXIMUM_MEMORY=536870912"
        "-sSTACK_SIZE=2097152"
        "-sMAX_WEBGL_VERSION=2"
        "-sPTHREAD_POOL_SIZE=3"
        "-sDISABLE_EXCEPTION_CATCHING=1"
        "-sEXPORTED_FUNCTIONS=['_malloc','_free','_main','_Wasm_OnFilePicked','_Wasm_CheckURLHash','_Wasm_LoadSharedData','_Wasm_InjectText','_Wasm_InjectKey','_Wasm_SetLayoutMode']"
        "-sEXPORTED_RUNTIME_METHODS=['UTF8ToString','stringToUTF8','lengthBytesUTF8','HEAPU8','ccall','cwrap']"
        "--shell-file" "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/web/shell.html"
    )
    set_target_properties(SIM_65C02 PROPERTIES SUFFIX ".html")
endif()

target_precompile_headers(SIM_65C02 PRIVATE
    <imgui.h>
    <cstdint>
    <vector>
    <string>
    <string_view>
    <memory>
    <algorithm>
    <functional>
    <utility>
    <array>
)

target_include_directories(SIM_65C02 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${imguifiledialog_SOURCE_DIR}
    ${imguicolortextedit_SOURCE_DIR}
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    ${FFMPEG_INCLUDE_DIRS}
)

target_sources(SIM_65C02 PRIVATE "${CASCADIA_MONO_CPP}")
if(EMSCRIPTEN)
    target_sources(SIM_65C02 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Compiler/CompilerFrontend_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/ConfigWatcher_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/SDKInstaller_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/SDKDownloader_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/AppUpdater_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/SDKManager_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformAppRuntime_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformCapabilities_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformFileTransfer_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformUtils_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformHooks_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/PlatformBootstrap_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GL/GLLoader_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GL/GLShaderDialect_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GLPboFrameGrabber_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GUI/MIDI/MIDICompilerPipeline_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GUI/Video/VideoReadback_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/MediaExporter_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/UpdateChecker_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/web/BrowserFileBridge_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/web/SharedUrlLoader_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/web/WebExports_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/FFmpegEncoder_Stub.cpp"
    )
else()
    target_sources(SIM_65C02 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/ConfigWatcher_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/SDKInstaller_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/SDKDownloader_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/AppUpdater_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Control/SDKManager_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformAppRuntime_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformCapabilities_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformFileTransfer_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/PlatformBootstrap_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GL/GLLoader_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GL/GLShaderDialect_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GLPboFrameGrabber_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GUI/MIDI/MIDICompilerPipeline_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/GUI/Video/VideoReadback_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/MediaExporter_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/UpdateChecker_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/web/BrowserFileBridge_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/web/SharedUrlLoader_Default.cpp"
    )
    if(WIN32)
        target_sources(SIM_65C02 PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Compiler/ProcessRunner_Win32.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformUtils_Win32.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformHooks_Default.cpp"
        )
    else()
        target_sources(SIM_65C02 PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Compiler/ProcessRunner_Posix.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformUtils_Posix.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/Platform/PlatformHooks_Linux.cpp"
        )
    endif()
endif()
add_dependencies(SIM_65C02 crt_shaders app_icons cascadia_mono)
if(NOT EMSCRIPTEN)
    target_sources(SIM_65C02 PRIVATE
        "${EMBEDDED_LLVM_MOS_CPP}"
        "${SDK_ZIP_CPP}"
    )
    add_dependencies(SIM_65C02 embedded_compilers sdk_resource)
    if(ENABLE_FFMPEG)
        if(FFMPEG_USE_CLI_BACKEND)
            target_sources(SIM_65C02 PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/FFmpegEncoder_Cli.cpp"
            )
        else()
            target_sources(SIM_65C02 PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/FFmpegEncoder.cpp"
            )
            if(FFMPEG_USE_DYNAMIC_LOADER)
                target_sources(SIM_65C02 PRIVATE
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/FFmpegRuntime_Dynamic.cpp"
                    "${EMBEDDED_FFMPEG_LINUX_CPP}"
                )
                add_dependencies(SIM_65C02 embedded_ffmpeg_bundle)
                target_link_libraries(SIM_65C02 PRIVATE ${CMAKE_DL_LIBS})
            else()
                target_sources(SIM_65C02 PRIVATE
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/FFmpegRuntime_Direct.cpp"
                )
            endif()
        endif()
    else()
        target_sources(SIM_65C02 PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Frontend/FFmpegEncoder_Stub.cpp"
        )
    endif()
endif()

target_compile_definitions(SIM_65C02 PRIVATE 
    IMGUI_DEFINE_MATH_OPERATORS 
    USE_BOOKMARK 
)
target_compile_definitions(SIM_65C02 PRIVATE PROJECT_VERSION="${GIT_VERSION}")
if(NOT DEFINED SDK_ZIP_EXPECTED_SHA256)
    set(SDK_ZIP_EXPECTED_SHA256 "")
endif()
target_compile_definitions(SIM_65C02 PRIVATE SDK_ZIP_EXPECTED_SHA256="${SDK_ZIP_EXPECTED_SHA256}")

if(SYSTEM_MOS_CLANG)
    target_compile_definitions(SIM_65C02 PRIVATE MOS_CLANG_DEFAULT_PATH="${SYSTEM_MOS_CLANG}")
endif()

if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    add_dependencies(SIM_65C02 app_metainfo)
    include(GNUInstallDirs)
    install(TARGETS SIM_65C02 RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${ICON_SVG}" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps" RENAME "dev.manufloso.sim_65c02.svg")
    install(FILES "${ICON_PNG}" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps" RENAME "dev.manufloso.sim_65c02.png")
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/flatpak/dev.manufloso.sim_65c02.desktop" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES "${METAINFO_XML_OUT}" DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
    if(NOT EMBED_SDK_ZIP)
        install(FILES "${SDK_ZIP}" DESTINATION "${CMAKE_INSTALL_DATADIR}/65c02-SIM" OPTIONAL)
    endif()
endif()

