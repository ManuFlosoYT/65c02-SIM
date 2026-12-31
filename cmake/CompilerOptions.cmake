set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POLICY_DEFAULT_CMP0069 NEW)

option(ENABLE_NATIVE_ARCH "Enable host-specific -march=native -mtune=native optimizations" OFF)
option(ENABLE_WASM_SIMD "Enable WebAssembly SIMD128 (-msimd128) optimizations" OFF)
set(PGO_MODE "OFF" CACHE STRING "Profile-Guided Optimization mode (OFF, GENERATE, USE)")
set_property(CACHE PGO_MODE PROPERTY STRINGS OFF GENERATE USE)

# shortcut: MinGW GCC 16 LTO hits ICE in symtab.cc:binds_to_current_def_p; re-enable once upstream GCC fixes it
if(NOT EMSCRIPTEN AND NOT (MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU"))
	include(CheckIPOSupported)
	check_ipo_supported(RESULT lto_supported OUTPUT error)

	if(lto_supported)
		message(STATUS "LTO (IPO) is compatible")
		set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
	else()
		message(STATUS "LTO (IPO) is not compatible: ${error}")
	endif()
endif()

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
endif()

if(UNIX AND NOT EMSCRIPTEN)
    find_program(MOLD_PATH mold)
    if(MOLD_PATH)
        set(CMAKE_LINKER_TYPE MOLD)
        add_link_options("-fuse-ld=mold")
        string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE " -Wl,--icf=safe")
    endif()
    execute_process(
        COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=libstdc++.a
        OUTPUT_VARIABLE LIBSTDCXX_STATIC_PATH
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    set(HAVE_STATIC_LIBSTDCXX OFF)
    if(IS_ABSOLUTE "${LIBSTDCXX_STATIC_PATH}" AND EXISTS "${LIBSTDCXX_STATIC_PATH}")
        set(HAVE_STATIC_LIBSTDCXX ON)
    endif()
    option(STATIC_LIBSTDCXX "Statically link libstdc++ and libgcc on Linux" OFF)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	set(_COMMON_OPT_FLAGS "-O3 -ffunction-sections -fdata-sections -fno-math-errno -fno-trapping-math")
	if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
		string(APPEND _COMMON_OPT_FLAGS " -fno-plt")
	endif()

	string(APPEND CMAKE_C_FLAGS_RELEASE " ${_COMMON_OPT_FLAGS} -DNDEBUG -fomit-frame-pointer")
	string(APPEND CMAKE_CXX_FLAGS_RELEASE " ${_COMMON_OPT_FLAGS} -DNDEBUG -fomit-frame-pointer")
	string(APPEND CMAKE_C_FLAGS_RELWITHDEBINFO " ${_COMMON_OPT_FLAGS}")
	string(APPEND CMAKE_CXX_FLAGS_RELWITHDEBINFO " ${_COMMON_OPT_FLAGS}")

	if(NOT WIN32)
		string(APPEND CMAKE_CXX_FLAGS_RELEASE " -fvisibility=hidden -fvisibility-inlines-hidden")
		string(APPEND CMAKE_CXX_FLAGS_RELWITHDEBINFO " -fvisibility=hidden -fvisibility-inlines-hidden")
	endif()
	if(NOT EMSCRIPTEN)
		string(APPEND CMAKE_EXE_LINKER_FLAGS_RELEASE " -Wl,-O3 -Wl,--as-needed -Wl,--gc-sections -s")
		string(APPEND CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO " -Wl,--gc-sections")
	endif()
endif()

if(ENABLE_NATIVE_ARCH AND NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
	if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		add_compile_options(-march=native -mtune=native)
	endif()
endif()

if(ENABLE_WASM_SIMD AND EMSCRIPTEN)
	add_compile_options(-msimd128)
endif()

if(PGO_MODE STREQUAL "GENERATE")
	if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		add_compile_options(-fprofile-generate)
		add_link_options(-fprofile-generate)
	endif()
elseif(PGO_MODE STREQUAL "USE")
	if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
		add_compile_options(-fprofile-use)
		if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
			add_compile_options(-fprofile-correction)
		endif()
		add_link_options(-fprofile-use)
	endif()
elseif(NOT PGO_MODE STREQUAL "OFF")
	message(FATAL_ERROR "Invalid PGO_MODE '${PGO_MODE}'. Expected OFF, GENERATE, or USE.")
endif()

if(WIN32)
	add_compile_definitions(_WIN32_WINNT=0x0A00 WINVER=0x0A00)
endif()

if(EMSCRIPTEN)
	add_compile_definitions(TARGET_WASM)
	string(APPEND CMAKE_C_FLAGS " -pthread")
	string(APPEND CMAKE_CXX_FLAGS " -pthread")
	string(APPEND CMAKE_C_FLAGS_RELEASE " -flto=full")
	string(APPEND CMAKE_CXX_FLAGS_RELEASE " -flto=full")
	add_link_options("-pthread")
	add_link_options("$<$<CONFIG:Release>:-O3>" "$<$<CONFIG:Release>:-flto=full>")
endif()

# Versioning logic
find_package(Git)
if(GIT_FOUND)
	execute_process(
								COMMAND ${GIT_EXECUTABLE} describe --tags --always --dirty
								WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
								OUTPUT_VARIABLE GIT_VERSION
								OUTPUT_STRIP_TRAILING_WHITESPACE
				)
else()
	set(GIT_VERSION "v0.0.0")
endif()

if("${GIT_VERSION}" STREQUAL "")
	set(GIT_VERSION "v0.0.0")
endif()
