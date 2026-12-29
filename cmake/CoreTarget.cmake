file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
    "src/Backend/*.cpp"
    "src/Backend/*.h"
    "src/Scripting/*.cpp"
    "src/Scripting/*.h"
    "src/Hardware/*.cpp"
    "src/Hardware/*.h"
)

list(FILTER CORE_SOURCES EXCLUDE REGEX ".*main\\.cpp$")
list(FILTER CORE_SOURCES EXCLUDE REGEX ".*_(Win32|Posix|Linux|Wasm|Default)\\.cpp$")

# Main Core Library
add_library(65c02_core STATIC ${CORE_SOURCES})
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(65c02_core PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-falign-functions=32;-falign-loops=32;-falign-jumps=32>
    )
endif()
target_sources(65c02_core PRIVATE "${SID_WAVETABLES_CPP}")

if(WIN32)
    target_sources(65c02_core PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Storage/VirtualFATPlatform_Win32.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Comm/ESP8266/ATPingPlatform_Win32.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Core/HardwarePlatform_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Core/Emulator/BinaryFileWatcher_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Audio/AudioRecorder_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Comm/ESP8266/ATHttpClient_Default.cpp"
    )
elseif(EMSCRIPTEN)
    target_sources(65c02_core PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Storage/VirtualFATPlatform_Posix.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Comm/ESP8266/ATPingPlatform_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Core/HardwarePlatform_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Core/Emulator/BinaryFileWatcher_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Audio/AudioRecorder_Wasm.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Comm/ESP8266/ATHttpClient_Wasm.cpp"
    )
else()
    target_sources(65c02_core PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Storage/VirtualFATPlatform_Posix.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Comm/ESP8266/ATPingPlatform_Posix.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Core/HardwarePlatform_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Core/Emulator/BinaryFileWatcher_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Audio/AudioRecorder_Default.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Hardware/Comm/ESP8266/ATHttpClient_Default.cpp"
    )
endif()
add_dependencies(65c02_core sid_wavetables)
target_compile_definitions(65c02_core PUBLIC ASIO_STANDALONE)
target_compile_definitions(65c02_core PUBLIC PROJECT_VERSION="${GIT_VERSION}")
if(EMSCRIPTEN)
    target_compile_definitions(65c02_core PUBLIC TARGET_WASM)
endif()
target_include_directories(65c02_core PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR} 
    ${CMAKE_CURRENT_SOURCE_DIR}/src 
    ${asio_SOURCE_DIR}/asio/include 
    ${miniz_SOURCE_DIR}
)
target_link_libraries(65c02_core PUBLIC 
    SDL3::SDL3 
    httplib::httplib 
    miniz 
    nlohmann_json::nlohmann_json
)
if(NOT EMSCRIPTEN AND WIN32)
    target_link_libraries(65c02_core PUBLIC ws2_32 crypt32 pathcch bcrypt)
endif()

target_precompile_headers(65c02_core PRIVATE
    <cstdint>
    <vector>
    <string>
    <string_view>
    <memory>
    <algorithm>
    <functional>
    <utility>
    <array>
    <variant>
    <optional>
    <span>
)

add_library(65c02_core_test ALIAS 65c02_core)
