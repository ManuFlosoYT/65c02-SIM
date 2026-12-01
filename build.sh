#!/bin/bash
set -e

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$REPO_ROOT"

source "$REPO_ROOT/src/build/common.sh"
source "$REPO_ROOT/src/build/deps_check.sh"

TARGET_OS="linux"
BUILD_TYPE="Release"
CMAKE_OPTS=""
DO_CLEAN=false
DO_RUN=false
FORCE_CONFIGURE=false
MINIMAL_CORE=false
LOCAL_SOURCES=false

while [[ $# -gt 0 ]]; do
    case "$1" in
        --minimal-core)
            MINIMAL_CORE=true
            shift
            ;;
        --local-sources)
            LOCAL_SOURCES=true
            shift
            ;;
        --clean)
            DO_CLEAN=true
            shift
            ;;
        --debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        --release)
            BUILD_TYPE="Release"
            shift
            ;;
        --run)
            DO_RUN=true
            shift
            ;;
        --reconfigure|--configure)
            FORCE_CONFIGURE=true
            shift
            ;;
        --target)
            TARGET_OS="$2"
            shift 2
            ;;
        --target=*)
            TARGET_OS="${1#*=}"
            shift
            ;;
        linux|win|web|flatpak)
            TARGET_OS="$1"
            shift
            ;;
        -h|--help)
            print_usage
            exit 0
            ;;
        *)
            echo "Unknown argument: $1"
            exit 1
            ;;
    esac
done

echo "Building for OS: $TARGET_OS in $BUILD_TYPE mode"

resolve_build_dir
clean_build_dir
ensure_dependencies_or_prompt "$TARGET_OS" "$MINIMAL_CORE"
detect_build_tools

if [ "$MINIMAL_CORE" = true ]; then
    source "$REPO_ROOT/src/build/target_minimal_core.sh"
elif [[ "$TARGET_OS" == "web" ]]; then
    source "$REPO_ROOT/src/build/target_web.sh"
elif [[ "$TARGET_OS" == "win" ]]; then
    source "$REPO_ROOT/src/build/target_win.sh"
elif [[ "$TARGET_OS" == "flatpak" ]]; then
    source "$REPO_ROOT/src/build/target_flatpak.sh"
else
    source "$REPO_ROOT/src/build/target_linux.sh"
fi

exit 0
