#!/bin/bash

MISSING_DEPS_LOGICAL=()

detect_pkg_manager() {
    if command -v dnf >/dev/null 2>&1; then
        echo "dnf"
    elif command -v apt-get >/dev/null 2>&1; then
        echo "apt-get"
    elif command -v pacman >/dev/null 2>&1; then
        echo "pacman"
    elif command -v zypper >/dev/null 2>&1; then
        echo "zypper"
    elif command -v apk >/dev/null 2>&1; then
        echo "apk"
    elif command -v xbps-install >/dev/null 2>&1; then
        echo "xbps-install"
    else
        echo "unknown"
    fi
}

_append_unique_dep() {
    local dep="$1"
    local existing
    for existing in "${MISSING_DEPS_LOGICAL[@]}"; do
        if [[ "$existing" == "$dep" ]]; then
            return 0
        fi
    done
    MISSING_DEPS_LOGICAL+=("$dep")
}

_has_sdl3_or_display_headers() {
    if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists sdl3 >/dev/null 2>&1; then
        return 0
    fi

    local cmake_dir
    for cmake_dir in /usr/lib*/cmake/SDL3 /usr/lib/*/cmake/SDL3 /usr/share/cmake/SDL3 /usr/local/lib*/cmake/SDL3; do
        if [ -d "$cmake_dir" ]; then
            return 0
        fi
    done

    local inc_root
    for inc_root in /usr/include /usr/local/include; do
        if [ -f "$inc_root/X11/Xlib.h" ] && [ -f "$inc_root/X11/extensions/Xrandr.h" ]; then
            return 0
        fi
        if [ -f "$inc_root/wayland-client.h" ]; then
            return 0
        fi
    done

    return 1
}

_has_openssl_headers() {
    command -v pkg-config >/dev/null 2>&1 && pkg-config --exists openssl >/dev/null 2>&1
}

_has_ffmpeg_headers() {
    command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libavcodec libavformat libswscale libavutil >/dev/null 2>&1
}

check_target_dependencies() {
    local target="${1:-linux}"
    local minimal_core="${2:-false}"
    MISSING_DEPS_LOGICAL=()

    if [[ "$target" == "flatpak" && "$minimal_core" != "true" ]]; then
        command -v flatpak >/dev/null 2>&1 || _append_unique_dep "flatpak"
        command -v flatpak-builder >/dev/null 2>&1 || _append_unique_dep "flatpak_builder"
        command -v python3 >/dev/null 2>&1 || _append_unique_dep "python3"
        command -v git >/dev/null 2>&1 || _append_unique_dep "git"
        command -v ostree >/dev/null 2>&1 || _append_unique_dep "ostree"
        [ ${#MISSING_DEPS_LOGICAL[@]} -eq 0 ]
        return $?
    fi

    command -v cmake >/dev/null 2>&1 || _append_unique_dep "cmake"
    command -v git >/dev/null 2>&1 || _append_unique_dep "git"
    command -v python3 >/dev/null 2>&1 || _append_unique_dep "python3"
    if ! command -v ninja >/dev/null 2>&1 && ! command -v make >/dev/null 2>&1; then
        _append_unique_dep "build_tool"
    fi

    if [[ "$minimal_core" == "true" || "$target" == "linux" ]]; then
        if ! command -v g++ >/dev/null 2>&1 && ! command -v clang++ >/dev/null 2>&1; then
            _append_unique_dep "cxx"
        fi
    fi

    if [[ "$minimal_core" != "true" ]]; then
        case "$target" in
            linux)
                command -v pkg-config >/dev/null 2>&1 || _append_unique_dep "pkg_config"
                if ! _has_sdl3_or_display_headers; then
                    _append_unique_dep "sdl3"
                fi
                if ! _has_openssl_headers; then
                    _append_unique_dep "openssl"
                fi
                if ! _has_ffmpeg_headers; then
                    _append_unique_dep "ffmpeg"
                fi
                ;;
            win)
                local has_mingw_cxx=false
                if command -v x86_64-w64-mingw32ucrt-g++ >/dev/null 2>&1 \
                    || command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1 \
                    || command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
                    has_mingw_cxx=true
                fi
                local has_dlltool=false
                if command -v x86_64-w64-mingw32ucrt-dlltool >/dev/null 2>&1 \
                    || command -v x86_64-w64-mingw32-dlltool >/dev/null 2>&1 \
                    || command -v dlltool >/dev/null 2>&1; then
                    has_dlltool=true
                fi
                if [ "$has_mingw_cxx" != true ] || [ "$has_dlltool" != true ]; then
                    _append_unique_dep "mingw"
                fi
                if ! command -v unzip >/dev/null 2>&1 && ! command -v tar >/dev/null 2>&1; then
                    _append_unique_dep "archive_tools"
                fi
                ;;
            web)
                command -v tar >/dev/null 2>&1 || _append_unique_dep "tar"
                ;;
        esac
    fi

    [ ${#MISSING_DEPS_LOGICAL[@]} -eq 0 ]
}

_map_dep_for_pkg_manager() {
    local pkg_mgr="$1"
    local dep="$2"

    case "$pkg_mgr:$dep" in
        dnf:cxx) echo "gcc-c++" ;;
        dnf:cmake) echo "cmake" ;;
        dnf:build_tool) echo "ninja-build" ;;
        dnf:python3) echo "python3" ;;
        dnf:git) echo "git" ;;
        dnf:pkg_config) echo "pkgconf-pkg-config" ;;
        dnf:sdl3) echo "SDL3-devel" ;;
        dnf:openssl) echo "openssl-devel" ;;
        dnf:ffmpeg) echo "libavcodec-free-devel libavformat-free-devel libswscale-free-devel libavutil-free-devel" ;;
        dnf:mingw) echo "ucrt64-gcc-c++ ucrt64-binutils" ;;
        dnf:flatpak) echo "flatpak" ;;
        dnf:flatpak_builder) echo "flatpak-builder" ;;
        dnf:ostree) echo "ostree" ;;
        dnf:archive_tools) echo "unzip tar" ;;
        dnf:tar) echo "tar" ;;

        apt-get:cxx) echo "g++" ;;
        apt-get:cmake) echo "cmake" ;;
        apt-get:build_tool) echo "ninja-build" ;;
        apt-get:python3) echo "python3" ;;
        apt-get:git) echo "git" ;;
        apt-get:pkg_config) echo "pkg-config" ;;
        apt-get:sdl3)
            if command -v apt-cache >/dev/null 2>&1 && apt-cache show libsdl3-dev >/dev/null 2>&1; then
                echo "libsdl3-dev"
            else
                echo "libx11-dev libxext-dev libxrandr-dev libxfixes-dev libxi-dev libxcursor-dev libwayland-dev libxkbcommon-dev libgl-dev"
            fi
            ;;
        apt-get:openssl) echo "libssl-dev" ;;
        apt-get:ffmpeg) echo "libavcodec-dev libavformat-dev libswscale-dev libavutil-dev" ;;
        apt-get:mingw) echo "g++-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64" ;;
        apt-get:flatpak) echo "flatpak" ;;
        apt-get:flatpak_builder) echo "flatpak-builder" ;;
        apt-get:ostree) echo "ostree" ;;
        apt-get:archive_tools) echo "unzip tar" ;;
        apt-get:tar) echo "tar" ;;

        pacman:cxx) echo "gcc" ;;
        pacman:cmake) echo "cmake" ;;
        pacman:build_tool) echo "ninja" ;;
        pacman:python3) echo "python" ;;
        pacman:git) echo "git" ;;
        pacman:pkg_config) echo "pkgconf" ;;
        pacman:sdl3) echo "sdl3" ;;
        pacman:openssl) echo "openssl" ;;
        pacman:ffmpeg) echo "ffmpeg" ;;
        pacman:mingw) echo "mingw-w64-gcc mingw-w64-binutils" ;;
        pacman:flatpak) echo "flatpak" ;;
        pacman:flatpak_builder) echo "flatpak-builder" ;;
        pacman:ostree) echo "ostree" ;;
        pacman:archive_tools) echo "unzip tar" ;;
        pacman:tar) echo "tar" ;;

        zypper:cxx) echo "gcc-c++" ;;
        zypper:cmake) echo "cmake" ;;
        zypper:build_tool) echo "ninja" ;;
        zypper:python3) echo "python3" ;;
        zypper:git) echo "git" ;;
        zypper:pkg_config) echo "pkg-config" ;;
        zypper:sdl3) echo "SDL3-devel" ;;
        zypper:openssl) echo "libopenssl-devel" ;;
        zypper:ffmpeg) echo "pkgconfig(libavcodec) pkgconfig(libavformat) pkgconfig(libswscale) pkgconfig(libavutil)" ;;
        zypper:mingw) echo "mingw64-cross-gcc-c++ mingw64-cross-binutils" ;;
        zypper:flatpak) echo "flatpak" ;;
        zypper:flatpak_builder) echo "flatpak-builder" ;;
        zypper:ostree) echo "ostree" ;;
        zypper:archive_tools) echo "unzip tar" ;;
        zypper:tar) echo "tar" ;;

        apk:cxx) echo "g++" ;;
        apk:cmake) echo "cmake" ;;
        apk:build_tool) echo "ninja" ;;
        apk:python3) echo "python3" ;;
        apk:git) echo "git" ;;
        apk:pkg_config) echo "pkgconf" ;;
        apk:sdl3) echo "sdl3-dev" ;;
        apk:openssl) echo "openssl-dev" ;;
        apk:ffmpeg) echo "ffmpeg-dev" ;;
        apk:mingw) echo "mingw-w64-gcc" ;;
        apk:flatpak) echo "flatpak" ;;
        apk:flatpak_builder) echo "flatpak-builder" ;;
        apk:ostree) echo "ostree" ;;
        apk:archive_tools) echo "unzip tar" ;;
        apk:tar) echo "tar" ;;

        xbps-install:cxx) echo "gcc" ;;
        xbps-install:cmake) echo "cmake" ;;
        xbps-install:build_tool) echo "ninja" ;;
        xbps-install:python3) echo "python3" ;;
        xbps-install:git) echo "git" ;;
        xbps-install:pkg_config) echo "pkgconf" ;;
        xbps-install:sdl3) echo "SDL3-devel" ;;
        xbps-install:openssl) echo "openssl-devel" ;;
        xbps-install:ffmpeg) echo "ffmpeg6-devel" ;;
        xbps-install:mingw) echo "cross-x86_64-w64-mingw32" ;;
        xbps-install:flatpak) echo "flatpak" ;;
        xbps-install:flatpak_builder) echo "flatpak-builder" ;;
        xbps-install:ostree) echo "ostree" ;;
        xbps-install:archive_tools) echo "unzip tar" ;;
        xbps-install:tar) echo "tar" ;;
    esac
}

build_install_command() {
    local pkg_mgr="$1"
    shift
    local -a pkgs=()
    local dep mapped tok existing found

    for dep in "$@"; do
        mapped=$(_map_dep_for_pkg_manager "$pkg_mgr" "$dep")
        for tok in $mapped; do
            found=false
            for existing in "${pkgs[@]}"; do
                if [[ "$existing" == "$tok" ]]; then
                    found=true
                    break
                fi
            done
            if [ "$found" != true ]; then
                pkgs+=("$tok")
            fi
        done
    done

    if [ ${#pkgs[@]} -eq 0 ]; then
        return 1
    fi

    case "$pkg_mgr" in
        dnf) echo "sudo dnf install -y ${pkgs[*]}" ;;
        apt-get) echo "sudo apt-get update && sudo apt-get install -y ${pkgs[*]}" ;;
        pacman) echo "sudo pacman -S --needed ${pkgs[*]}" ;;
        zypper) echo "sudo zypper install -y ${pkgs[*]}" ;;
        apk) echo "sudo apk add ${pkgs[*]}" ;;
        xbps-install) echo "sudo xbps-install -Sy ${pkgs[*]}" ;;
        *) return 1 ;;
    esac
}

write_missing_deps_file() {
    local reason="$1"
    local missing_logical_list="$2"
    local out_file="${REPO_ROOT:-.}/missing_dependencies.txt"
    local pkg_mgr
    pkg_mgr=$(detect_pkg_manager)

    local -a deps_arr=()
    read -r -a deps_arr <<< "$missing_logical_list"

    local suggested_cmd=""
    if [ "$pkg_mgr" != "unknown" ] && [ ${#deps_arr[@]} -gt 0 ]; then
        suggested_cmd=$(build_install_command "$pkg_mgr" "${deps_arr[@]}" || true)
    fi

    local fedora_cmd ubuntu_cmd arch_cmd suse_cmd
    fedora_cmd=$(build_install_command "dnf" "${deps_arr[@]}" || true)
    ubuntu_cmd=$(build_install_command "apt-get" "${deps_arr[@]}" || true)
    arch_cmd=$(build_install_command "pacman" "${deps_arr[@]}" || true)
    suse_cmd=$(build_install_command "zypper" "${deps_arr[@]}" || true)

    {
        echo "Timestamp: $(date -u +"%Y-%m-%dT%H:%M:%SZ")"
        echo "Reason: $reason"
        echo "Target OS: ${TARGET_OS:-linux} (minimal-core=${MINIMAL_CORE:-false})"
        echo "Detected package manager: $pkg_mgr"
        echo "Missing logical dependencies: ${missing_logical_list:-none}"
        echo ""
        if [ -n "$suggested_cmd" ]; then
            echo "Suggested install command ($pkg_mgr):"
            echo "  $suggested_cmd"
            echo ""
        fi
        echo "Package hints for major distributions:"
        echo "  Fedora (dnf):          ${fedora_cmd:-N/A}"
        echo "  Debian/Ubuntu (apt):   ${ubuntu_cmd:-N/A}"
        echo "  Arch Linux (pacman):   ${arch_cmd:-N/A}"
        echo "  openSUSE (zypper):     ${suse_cmd:-N/A}"
        echo ""
        echo "Note: For Linux GUI builds when SDL3 system packages are unavailable on older LTS distros,"
        echo "FetchContent builds SDL3 from source if X11/Xrandr or Wayland dev headers are installed"
        echo "(e.g. libX11-devel libXrandr-devel wayland-devel / libx11-dev libxrandr-dev libwayland-dev)."
    } > "$out_file"
}

_prompt_dependency_recovery() {
    local reason="$1"
    shift
    local -a deps=("$@")
    local pkg_mgr
    pkg_mgr=$(detect_pkg_manager)
    local out_file="${REPO_ROOT:-.}/missing_dependencies.txt"

    if [ "$pkg_mgr" = "unknown" ] || ! [ -t 0 ]; then
        write_missing_deps_file "$reason" "${deps[*]}"
        echo "Error: $reason (${deps[*]})." >&2
        echo "Details written to: $out_file" >&2
        return 1
    fi

    local install_cmd
    install_cmd=$(build_install_command "$pkg_mgr" "${deps[@]}" || true)
    if [ -z "$install_cmd" ]; then
        write_missing_deps_file "$reason" "${deps[*]}"
        echo "Error: Could not build install command for: ${deps[*]}." >&2
        echo "Details written to: $out_file" >&2
        return 1
    fi

    echo ""
    echo "============================================================"
    echo "Missing required dependencies (${deps[*]}):"
    echo "  $install_cmd"
    echo "============================================================"
    echo "  [y] Grant root (sudo) to install automatically now and retry"
    echo "  [c] Copy and paste the command in another terminal (press Enter when done to retry)"
    echo "  [n] Decline root / cancel (writes missing_dependencies.txt and exits)"

    local choice
    read -r -p "Select an option [y/c/n]: " choice
    case "$choice" in
        y|Y)
            echo "Running: $install_cmd"
            local install_rc=0
            set +e
            bash -c "$install_cmd"
            install_rc=$?
            set -e
            if [ "$install_rc" -ne 0 ]; then
                echo "Warning: Install command exited with code $install_rc." >&2
            fi
            return 0
            ;;
        c|C)
            read -r -p "Press Enter once you have finished installing the dependencies to retry... " _
            return 0
            ;;
        *)
            write_missing_deps_file "$reason" "${deps[*]}"
            echo "Cancelled. Missing dependencies written to: $out_file" >&2
            return 1
            ;;
    esac
}

ensure_dependencies_or_prompt() {
    local target="${1:-linux}"
    local minimal_core="${2:-false}"

    while ! check_target_dependencies "$target" "$minimal_core"; do
        if ! _prompt_dependency_recovery "Missing required build dependencies" "${MISSING_DEPS_LOGICAL[@]}"; then
            return 1
        fi
    done

    return 0
}

handle_cmake_configure_failure() {
    local target="${1:-linux}"
    local minimal_core="${2:-false}"
    local log_file="$3"

    MISSING_DEPS_LOGICAL=()
    check_target_dependencies "$target" "$minimal_core" || true

    if [ ${#MISSING_DEPS_LOGICAL[@]} -eq 0 ] && [ -f "$log_file" ]; then
        if grep -qiE "SDL_VIDEO_DRIVER|SDL3|libX11|Xrandr|wayland|OpenGL|GLX" "$log_file"; then
            _append_unique_dep "sdl3"
        fi
        if grep -qiE "OpenSSL|libssl|libcrypto" "$log_file"; then
            _append_unique_dep "openssl"
        fi
        if grep -qiE "libavcodec|libavformat|libswscale|libavutil|FFMPEG" "$log_file"; then
            _append_unique_dep "ffmpeg"
        fi
        if grep -qiE "CMAKE_CXX_COMPILER|CMAKE_C_COMPILER|No CMAKE_CXX_COMPILER" "$log_file"; then
            if [[ "$target" == "win" ]]; then
                _append_unique_dep "mingw"
            else
                _append_unique_dep "cxx"
            fi
        fi
        if grep -qiE "FindPkgConfig|PKG_CONFIG_EXECUTABLE" "$log_file"; then
            _append_unique_dep "pkg_config"
        fi
        if grep -qiE "mingw|windres|dlltool" "$log_file"; then
            _append_unique_dep "mingw"
        fi
        if [ ${#MISSING_DEPS_LOGICAL[@]} -eq 0 ] && grep -qiE "Could not find|readelf" "$log_file"; then
            if [[ "$target" == "win" ]]; then
                _append_unique_dep "mingw"
            elif [[ "$target" == "linux" && "$minimal_core" != "true" ]]; then
                _append_unique_dep "sdl3"
            else
                _append_unique_dep "cxx"
            fi
        fi
    fi

    if [ ${#MISSING_DEPS_LOGICAL[@]} -eq 0 ]; then
        return 1
    fi

    _prompt_dependency_recovery "CMake configure failed due to missing system packages/headers" "${MISSING_DEPS_LOGICAL[@]}"
}
