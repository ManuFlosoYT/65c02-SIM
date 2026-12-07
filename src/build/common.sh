#!/bin/bash

print_usage() {
    echo "Usage: ./build.sh [OPTIONS] [linux|win|web|flatpak]"
    echo "Options:"
    echo "  --release          Build in Release mode (default)"
    echo "  --debug            Build in Debug mode"
    echo "  --clean            Clean build directory before building"
    echo "  --reconfigure      Force CMake reconfiguration"
    echo "  --minimal-core     Build only minimal headless core for NSF compilation"
    echo "  --local-sources    Build Flatpak from local workspace checkout (for CI)"
    echo "  --run              Run application after build"
    echo "  --target <os>      Target OS: linux, win, web, flatpak"
    echo "  -h, --help         Show this help message"
}

resolve_build_dir() {
    if [ "$MINIMAL_CORE" = true ]; then
        BUILD_DIR="build/nsf_core"
    elif [[ "$TARGET_OS" == "win" ]]; then
        if [[ "$BUILD_TYPE" == "Debug" ]]; then BUILD_DIR="build_win/debug"; else BUILD_DIR="build_win/release"; fi
    elif [[ "$TARGET_OS" == "web" ]]; then
        BUILD_DIR="build/web"
    elif [[ "$TARGET_OS" == "flatpak" ]]; then
        BUILD_DIR="build/flatpak-build"
    else
        if [[ "$BUILD_TYPE" == "Debug" ]]; then BUILD_DIR="build/debug"; else BUILD_DIR="build/release"; fi
    fi
}

clean_build_dir() {
    if [ "$DO_CLEAN" = true ]; then
        echo "Cleaning build directory ($BUILD_DIR)..."
        rm -rf "$BUILD_DIR"
    fi
}

detect_build_tools() {
    if command -v ccache >/dev/null 2>&1; then
        echo "ccache found, enabling..."
        export CCACHE_SLOPPINESS="pch_defines,time_macros"
        CMAKE_OPTS="$CMAKE_OPTS -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
        ccache -M 15G >/dev/null 2>&1 || true
        if [ "$DO_CLEAN" = true ]; then
            ccache -z
        fi
    fi

    if command -v ninja >/dev/null 2>&1; then
        echo "Ninja found, using it as generator..."
        export CMAKE_GENERATOR=Ninja

        if [ -f "$BUILD_DIR/CMakeCache.txt" ]; then
            if grep -q "CMAKE_GENERATOR:INTERNAL=Unix Makefiles" "$BUILD_DIR/CMakeCache.txt"; then
                echo "Generator mismatch detected (Unix Makefiles -> Ninja). Cleaning build directory..."
                rm -rf "$BUILD_DIR"
            fi
        fi
    fi

    if command -v mold >/dev/null 2>&1; then
        if [[ "$TARGET_OS" == "linux" || "$MINIMAL_CORE" == true ]]; then
            echo "mold found, enabling..."
            CMAKE_OPTS="$CMAKE_OPTS -DCMAKE_LINKER_TYPE=MOLD"
        fi
    fi
}

run_cmake_configure() {
    local use_emcmake=false
    if [[ "${1:-}" == "--emcmake" ]]; then
        use_emcmake=true
        shift
    fi

    if [ -f "$BUILD_DIR/CMakeCache.txt" ] && [ "$FORCE_CONFIGURE" != true ]; then
        echo "Skipping CMake configure (cache found). Use --reconfigure to force it."
        return 0
    fi

    local -a extra_opts=()
    if [ -n "${CMAKE_OPTS:-}" ]; then
        read -r -a extra_opts <<< "$CMAKE_OPTS"
    fi

    local -a cmd=()
    if [ "$use_emcmake" = true ]; then
        cmd+=(emcmake)
    fi
    cmd+=(cmake -S . -B "$BUILD_DIR" "-DCMAKE_BUILD_TYPE=$BUILD_TYPE" "$@" "${extra_opts[@]}")

    local log_file
    log_file=$(mktemp)

    while true; do
        local rc=0
        set +e
        "${cmd[@]}" 2>&1 | tee "$log_file"
        rc=${PIPESTATUS[0]}
        set -e

        if [ "$rc" -eq 0 ]; then
            rm -f "$log_file"
            return 0
        fi

        if handle_cmake_configure_failure "$TARGET_OS" "$MINIMAL_CORE" "$log_file"; then
            rm -f "$BUILD_DIR/CMakeCache.txt"
            continue
        fi

        rm -f "$log_file"
        return "$rc"
    done
}

run_cmake_build() {
    cmake --build "$BUILD_DIR" -j"$(nproc)"
}

print_ccache_stats() {
    if command -v ccache >/dev/null 2>&1; then
        ccache -s
    fi
}
