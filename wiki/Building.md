# Building 65c02-SIM from Source

This guide provides a comprehensive walkthrough for building the **65c02-SIM** emulator on **Linux** (Fedora, Ubuntu/Debian, Arch Linux, openSUSE), including cross-compilation for **Windows** and **WebAssembly**.

---

## Table of Contents

- [Overview & Architecture](#overview--architecture)
- [Prerequisites & Package Setup](#prerequisites--package-setup)
  - [Linux (Fedora / Ubuntu / Arch / openSUSE / Alpine / Void)](#linux-fedora--ubuntu--arch--opensuse--alpine--void)
  - [Windows Cross-Compilation Prerequisites](#windows-cross-compilation-prerequisites)
  - [WebAssembly Prerequisites](#webassembly-prerequisites)
  - [Optional SDK & Flatpak Tools](#optional-sdk--flatpak-tools)
- [Repository Structure](#repository-structure)
- [Unified Build Script (`build.sh` & `src/build/`)](#unified-build-script-buildsh--srcbuild)
  - [Modular Script Architecture (`src/build/`)](#modular-script-architecture-srcbuild)
  - [Command-Line Options](#command-line-options)
  - [Linux Build](#linux-build)
  - [Windows Cross-Compilation](#windows-cross-compilation)
  - [WebAssembly Build](#webassembly-build)
  - [Headless Minimal NSF Runner](#headless-minimal-nsf-runner)
- [Flatpak Build & Packaging](#flatpak-build--packaging)
- [CMake Presets](#cmake-presets)
- [Toolchain & Compiler Optimizations](#toolchain--compiler-optimizations)
  - [C++23 Standard](#c23-standard)
  - [Mold Linker Integration](#mold-linker-integration)
  - [ccache Acceleration & Precompiled Headers (PCH)](#ccache-acceleration--precompiled-headers-pch)
  - [Link-Time Optimization (LTO) & Compiler Flags](#link-time-optimization-lto--compiler-flags)
  - [Opt-In Architecture & PGO Options](#opt-in-architecture--pgo-options)
- [Dependency Resolution (`Dependencies.cmake`)](#dependency-resolution-dependenciescmake)
  - [CMake Dependency & Feature Options](#cmake-dependency--feature-options)
- [Embedded Resources Pipeline](#embedded-resources-pipeline)
- [CI/CD Automation](#cicd-automation)

---

## Overview & Architecture

The 65c02-SIM build system is modularized using modern **CMake 3.28+** and **C++23**, accelerated with `mold` and `ccache`. The project is divided into clean CMake modules located in `cmake/`:

- `CompilerOptions.cmake`: Global C++23 standards, optimization flags, mold linker configuration, and ccache launchers.
- `Dependencies.cmake`: Automated external dependency acquisition via `FetchContent`.
- `EmbeddedResources.cmake`: Custom compilation targets embedding binary assets, CRT shaders, icons, and LLVM-MOS compiler headers into C++ sources.
- `CoreTarget.cmake`: Emulation engine static library (`65c02_core`).
- `FrontendTarget.cmake`: Graphical user interface executable (`SIM_65C02`) built with Dear ImGui, SDL3, and OpenGL.
- `UnitTests.cmake`: High-speed Unity Build testing harness using Google Test (`unit_tests`).
- `MinimalNSFRunner.cmake`: Lightweight headless target for NES Sound Format playback and subroutine tracing (`--minimal-core`).

---

## Prerequisites & Package Setup

65c02-SIM keeps host requirements minimal by using a native OpenGL loader (`GLLoader`, replacing GLAD/Jinja2) and a pure-Python PNG/ICO icon pipeline (removing ImageMagick, `rsvg-convert`, and Pillow from the C++ build). On Linux, it dynamically links system **OpenSSL** (`USE_SYSTEM_OPENSSL=AUTO`), **FFmpeg** (`USE_SYSTEM_FFMPEG=ON`), **SDL3** (`USE_SYSTEM_SDL3=AUTO`), and **miniz** (`USE_SYSTEM_MINIZ=AUTO`) when available; Windows builds default to static **MbedTLS 3.6.5** and self-contained **BtbN FFmpeg** runtime embedding.

### Linux (Fedora / Ubuntu / Arch / openSUSE / Alpine / Void)

Install the toolchain, SDL3, OpenSSL, and FFmpeg development packages for your distribution:

- **Fedora (`dnf`, no RPM Fusion required):**
  ```bash
  sudo dnf install -y gcc-c++ cmake ninja-build mold ccache git tar xz python3 pkgconf-pkg-config SDL3-devel openssl-devel libavcodec-free-devel libavformat-free-devel libswscale-free-devel libavutil-free-devel
  ```
- **Ubuntu / Debian (`apt`):**
  ```bash
  sudo apt update
  sudo apt install -y g++ cmake ninja-build mold ccache git tar xz-utils python3 pkg-config libsdl3-dev libssl-dev libavcodec-dev libavformat-dev libavutil-dev libswscale-dev
  ```
- **Arch Linux (`pacman`):**
  ```bash
  sudo pacman -S --needed gcc cmake ninja mold ccache git tar xz python pkgconf sdl3 openssl ffmpeg
  ```
- **openSUSE (`zypper`):**
  ```bash
  sudo zypper install -y gcc-c++ cmake ninja mold ccache git tar xz python3 pkgconf-pkg-config SDL3-devel libopenssl-devel 'pkgconfig(libavcodec)' 'pkgconfig(libavformat)' 'pkgconfig(libswscale)' 'pkgconfig(libavutil)'
  ```
- **Alpine (`apk`):**
  ```bash
  sudo apk add g++ cmake ninja mold ccache git tar xz python3 pkgconf sdl3-dev openssl-dev ffmpeg-dev
  ```
- **Void Linux (`xbps-install`):**
  ```bash
  sudo xbps-install -Sy gcc cmake ninja mold ccache git tar xz python3 pkg-config SDL3-devel openssl-devel ffmpeg6-devel
  ```

> **Note:** On **Ubuntu 24.04 / Debian 12** where `libsdl3-dev` is unavailable in the default repositories, omit `libsdl3-dev`: CMake (`USE_SYSTEM_SDL3=AUTO`) automatically falls back to building SDL3 via `FetchContent` (requiring X11/Wayland/audio development headers). Fedora's `ffmpeg-free` packages work out of the box with no RPM Fusion repository required. Static `libstdc++` linking is disabled by default on Linux (`STATIC_LIBSTDCXX=OFF`) and reserved for the generic CI release binary.

### Windows Cross-Compilation Prerequisites

Cross-compiling 65c02-SIM for 64-bit Windows requires a MinGW-w64 cross-compiler and `unzip` (plus optional `wine` to execute `unit_tests.exe`):

- **Fedora (`dnf`):** `ucrt64-gcc ucrt64-gcc-c++ ucrt64-crt ucrt64-headers ucrt64-binutils unzip`
- **Ubuntu / Debian (`apt`):** `gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64 unzip`
- **Arch Linux (`pacman`):** `mingw-w64-gcc unzip`
- **openSUSE (`zypper`):** `mingw64-cross-gcc mingw64-cross-gcc-c++ unzip`

### WebAssembly Prerequisites

- **CMake 3.24+**
- **Python 3.9+**
- **Git**
- **Node.js** (Optional, provides `npx serve` for local testing)

The build script `./build.sh --target web` (`src/build/target_web.sh`) will automatically clone and activate a local isolated Emscripten SDK (`emsdk_local/`) if `emcmake` is not present in your system `PATH`.

### Optional SDK & Flatpak Tools

- **SDK Bundle (`-DBUILD_SDK_BUNDLE=ON`):** `cc65`, `dosfstools`, `mtools`, `zip`, and Python modules `pillow` + `mido`.
- **Flatpak (`--target flatpak`):** `flatpak`, `flatpak-builder`, `desktop-file-utils`, `appstream`, plus the Flathub `26.08` runtime and SDK (`org.freedesktop.Platform//26.08`, `org.freedesktop.Sdk//26.08`, `org.flatpak.Builder`).

---

## Repository Structure

65c02-SIM uses a unified monorepo on `master` containing the simulator C++ source, SDK, MicroDOS, MSBasic, conversion tools, assets, and wiki documentation in a single repository tree:

```
65c02-SIM/                     (Unified monorepo on master)
├── assets/                    (MIDI, NSF, VRAM assets, MicroDOS strings, screenshots)
├── cmake/                     (CMake build modules & resource embedder)
├── flatpak/                   (Flatpak manifest & AppStream metadata)
├── sdk/                       (6502 C/ASM SDK, linker scripts, BIOS, build scripts)
│   ├── microdos/              (MicroDOS guest operating system & apps)
│   └── msbasic/               (Microsoft BASIC 6502 port)
├── src/                       (Simulator C++23 source, frontend & unit tests)
│   └── build/                 (Modular build helpers invoked by build.sh)
├── tools/                     (Linker generators, MIDI-to-SID & image converters)
└── wiki/                      (Technical documentation synced to GitHub Wiki)
```

To clone the repository:

```bash
git clone https://github.com/ManuFlosoYT/65c02-SIM.git
cd 65c02-SIM
```

Direct CMake compilation works out of the box (`cmake -B build && cmake --build build`), or you can use `./build.sh` for automated dependency checking, toolchain setup, and packaging.

---

## Unified Build Script (`build.sh` & `src/build/`)

The repository includes a unified entry point, `./build.sh`, which delegates to modular scripts under `src/build/` to automate dependency checks, cache management, compiler launchers, target platform selection, tests, and artifact packaging.

### Modular Script Architecture (`src/build/`)

- **`src/build/common.sh`**: Shared CLI argument parsing, build directory resolution, `ccache` / `Ninja` / `mold` auto-detection, and common logging helpers.
- **`src/build/deps_check.sh`**: Interactive cross-distro dependency checker supporting `apt-get`, `dnf`, `pacman`, `zypper`, `apk`, and `xbps-install`. Checks toolchain, SDL3 (with automatic `FetchContent` fallback guidance on Ubuntu/Debian releases lacking `libsdl3-dev`), OpenSSL, and FFmpeg development packages. When required tools or libraries are missing, it offers automatic installation (re-invoking with root privileges or printing copy-pasteable install commands with an interactive retry loop) and writes a `missing_dependencies.txt` fallback file if automated installation cannot proceed.
- **`src/build/target_linux.sh`**: Configures and compiles native Linux Release/Debug builds and executes `ctest`.
- **`src/build/target_win.sh`**: Configures and compiles 64-bit Windows cross-builds via `cmake/mingw-toolchain.cmake` and runs `unit_tests.exe` under `wine` when present.
- **`src/build/target_web.sh`**: Bootstraps `emsdk_local/` if needed, runs `emcmake`, copies `coi-serviceworker.js`, and builds `output/web/roms/roms.json` using Python 3's standard-library `json` module.
- **`src/build/target_flatpak.sh` & `src/build/flatpak_sync.py`**: Synchronizes release metadata (`tag`, `commit`, and AppStream `<releases>`) via the GitHub API (falling back to local `git` when offline), runs desktop/metainfo/Flatpak linting, and builds the `.flatpak` bundle.

### Command-Line Options

```bash
./build.sh [OPTIONS] [linux|win|web|flatpak]
```

| Flag | Parameter / Format | Description |
|---|---|---|
| `--target` | `linux`, `win`, `web`, `flatpak` | Specifies the compilation target platform (default: `linux`). |
| `--release` | None | Builds in optimized `Release` mode with LTO enabled (default). |
| `--debug` | None | Builds in `Debug` mode with full symbols and assertions. |
| `--clean` | None | Wipes the target build folder before compiling. |
| `--reconfigure` / `--configure` | None | Forces CMake to re-run configuration step. |
| `--minimal-core` | None | Builds only the lightweight headless NSF audio runner executable. |
| `--run` | None | For web builds, launches the local HTTP server and opens browser. For Flatpak builds, installs and runs `dev.manufloso.sim_65c02`. |
| `-h`, `--help` | None | Displays help and usage information. |

### Build Directory Hierarchy

Build artifacts are separated by platform and configuration to prevent cache pollution:

| Target | Build Mode | Build Path | Output Executable |
|---|---|---|---|
| **Linux** | Release | `build/release/` | `output/SIM_65C02` |
| **Linux** | Debug | `build/debug/` | `output/SIM_65C02` |
| **Windows** | Release | `build_win/release/` | `output/SIM_65C02.exe` |
| **Windows** | Debug | `build_win/debug/` | `output/SIM_65C02.exe` |
| **WebAssembly** | Release / Debug | `build/web/` | `output/web/index.html` |
| **Flatpak** | Release | `build/flatpak-build/` (repo: `build/flatpak-repo/`) | `output/dev.manufloso.sim_65c02.flatpak` |
| **Minimal NSF** | Minimal Core | `build/nsf_core/` | `output/SIM_65C02` |

---

### Linux Build

To compile for Linux:

```bash
# Standard Release build
./build.sh

# Debug build with clean configuration
./build.sh --target linux --debug --clean

# Execute compiled emulator binary
./output/SIM_65C02
```

During Linux builds, `src/build/target_linux.sh`:
1. Detects `ccache` and configures it with a 15 GB cache ceiling (`CCACHE_SLOPPINESS="pch_defines,time_macros"`).
2. Detects `Ninja` as the high-speed build generator.
3. Enforces the `mold` linker for sub-second linking.
4. Compiles `65c02_core`, `imgui_lib`, and `SIM_65C02`, linking dynamically against system SDL3, OpenSSL, FFmpeg (`USE_SYSTEM_FFMPEG=ON` via `pkg-config`), and `miniz` when detected (reducing the executable size dramatically compared to embedded runtime builds). Pass `-DUSE_SYSTEM_FFMPEG=CLI` to shell out to a system `ffmpeg` binary via POSIX pipes, or `-DUSE_SYSTEM_FFMPEG=OFF` to embed prebuilt BtbN FFmpeg shared libraries (`FFmpegRuntime_Dynamic`).
   - **FFmpeg Codec Cascade:** Video recording selects the first available encoder at runtime — **MP4**: `libx264` -> `libopenh264` -> `H.264` -> `MPEG-4`; **MKV**: additionally tries `libvpx-vp9`, `libvpx`, and `libsvtav1` — working out of the box on `org.freedesktop.Platform//26.08` and Fedora `ffmpeg-free` without requiring `codecs-extra` or `libx264`.
5. Executes the complete Google Test suite via `ctest --test-dir <build_dir> -j $(nproc) --output-on-failure`.
6. Copies the finished binary to `output/SIM_65C02`.

---

### Windows Cross-Compilation

To cross-compile a 64-bit Windows binary from Linux using MinGW-w64:

```bash
# Standard Release Windows build
./build.sh --target win

# Clean Debug Windows build
./build.sh --target win --debug --clean
```

The Windows cross-compilation pipeline (`src/build/target_win.sh`):
- Applies cross-distro `cmake/mingw-toolchain.cmake`, which automatically selects Fedora's UCRT64 compilers (`x86_64-w64-mingw32ucrt-gcc` / `g++`) or standard Debian/Ubuntu/Arch MinGW-w64 compilers (`x86_64-w64-mingw32-gcc` / `g++`).
- Statically links GCC runtime libraries (`-static -static-libgcc -static-libstdc++`) and sets an 8 MB thread stack (`-Wl,--stack,8388608`).
- Links against required Windows API libraries: `ws2_32`, `crypt32`, `pathcch`, `bcrypt`, and `opengl32` (with static MbedTLS 3.6.5 by default for TLS).
- Automatically fetches prebuilt FFmpeg Windows builds (BtbN) and links them via delay-import libraries (`libdelayimp`). The runtime DLLs (`avcodec-*.dll`, `avformat-*.dll`, `avutil-*.dll`, `swscale-*.dll`) are embedded directly into the PE executable as `RCDATA` resources (`FFmpegRuntime_Dynamic`), pre-checked with `SizeofResource` before `LoadResource`, decompressed via streaming 64 KB `mz_inflate`, and extracted lazily on demand via `EnsureVideoEncoderDependencies()` to `%LOCALAPPDATA%\65c02-SIM\bin\`. This produces a completely standalone single `output/SIM_65C02.exe` without requiring external DLLs.
- Runs unit tests under `wine` if installed on the host system.

---

### WebAssembly Build

To compile the simulator into WebAssembly:

```bash
# Compile WebAssembly build
./build.sh --target web

# Compile, launch local server, and open in browser
./build.sh --target web --run
```

The WebAssembly compilation process (`src/build/target_web.sh`):
- Checks for an activated Emscripten environment. If missing, automatically downloads, installs, and activates `emsdk_local/`.
- Configures Emscripten with POSIX threads (`-pthread`), Web Workers (`-sPTHREAD_POOL_SIZE=8`), WebGL 2.0 (`-sMAX_WEBGL_VERSION=2`), and dynamic memory allocation up to 4 GB (`-sMAXIMUM_MEMORY=4294967296`).
- Embeds HTML5 shell template `src/Frontend/web/shell.html`.
- Copies Cross-Origin Isolation service worker `coi-serviceworker.js` to `output/web/`.
- Catalogs existing cartridges, MIDI files, and VRAM files into `output/web/roms/roms.json` using Python 3's standard-library `json` module.
- When `--run` is supplied, starts `npx serve` (or `python3 -m http.server`) on port `8080` and opens `http://localhost:8080`.

For complete details on browser features and Cross-Origin Isolation, refer to [WebAssembly Build](WebAssembly-Build).

---

### Headless Minimal NSF Runner

To build a standalone headless runner with minimal dependencies for NES Sound Format execution and subroutine tracing:

```bash
./build.sh --minimal-core
```

This bypasses GUI and audio window libraries (`SDL3`, `ImGui`, `OpenGL`), compiling only:
- `NSFRunner_main.cpp`
- `NSFRunner.cpp`
- `CPU.cpp`
- Hardware bus and profiler components (`Bus.cpp`, `SubroutineProfiler.cpp`, `PageCrossTracker.cpp`, `SymbolTable.cpp`, `DbgFormatParser.cpp`).

Output binary is placed in `output/SIM_65C02`.

---

## Flatpak Build & Packaging

65c02-SIM includes a self-contained Flatpak recipe and Flathub AppStream metadata under `flatpak/`:

- `flatpak/dev.manufloso.sim_65c02.yml`: Flatpak builder manifest targeting `org.freedesktop.Platform` / `org.freedesktop.Sdk` `26.08`.
- `flatpak/python3-modules.yml`: Sub-manifest defining the offline Python 3 module dependencies (`mido`, `pillow` — used when building `SDK.zip` via `-DBUILD_SDK_BUNDLE=ON`).
- `flatpak/dev.manufloso.sim_65c02.desktop`: Desktop launcher entry (`dev.manufloso.sim_65c02`).
- `flatpak/dev.manufloso.sim_65c02.metainfo.xml`: AppStream metadata and screenshots referencing `assets/screenshots/`.

### Local Flatpak Build

Install `flatpak` and `flatpak-builder`, add the Flathub remote, and install the `26.08` runtime, SDK, and `org.flatpak.Builder` (for linting):

```bash
sudo dnf install -y flatpak flatpak-builder
flatpak remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install -y flathub org.freedesktop.Platform//26.08 org.freedesktop.Sdk//26.08 org.flatpak.Builder
./build.sh --target flatpak

# Install and launch the generated bundle (or pass --run above)
flatpak install -y --user --reinstall output/dev.manufloso.sim_65c02.flatpak
flatpak run dev.manufloso.sim_65c02
```

By default, `./build.sh --target flatpak` (`src/build/target_flatpak.sh` + `src/build/flatpak_sync.py`) automatically synchronizes release metadata via the GitHub API (falling back to local `git` if offline)—updating the `<releases>` version and date in `flatpak/dev.manufloso.sim_65c02.metainfo.xml`, as well as the `master` tag and commit in `flatpak/dev.manufloso.sim_65c02.yml`—before running `flatpak-builder --force-clean --repo=build/flatpak-repo build/flatpak-build flatpak/dev.manufloso.sim_65c02.yml` and bundling `output/dev.manufloso.sim_65c02.flatpak`. Pass `--run` to install and launch the bundle automatically after building.

When building inside CI or before a tag is pushed to GitHub, pass `--local-sources` (`./build.sh --target flatpak --local-sources`) to build from the checked-out workspace instead of the remote Git tag source.

Every `./build.sh --target flatpak` run also performs automatic validation:
- `desktop-file-validate` on `flatpak/dev.manufloso.sim_65c02.desktop`.
- `appstreamcli validate` on `flatpak/dev.manufloso.sim_65c02.metainfo.xml`.
- `flatpak-builder-lint` (via `org.flatpak.Builder`) on the manifest and generated OSTree repository.

### Bundled Runtime Tools

To make the built-in IDE, cartridge generator, and media recording tools work without host packages, the Flatpak manifest bundles the following dependencies into `/app`:

- **LLVM-MOS (`llvm-mos` & `llvm-mos-sdk` `v23.4.0`):** Compiled from source via `buildsystem: cmake-ninja` across `x86_64` and `aarch64` (stripping `clang-tools-extra` from `MOS.cmake`), installed under `/app/toolchain/` and exposed to CMake via `-DLLVM_MOS_DIR=/app/toolchain/bin` (`MOS_CLANG_DEFAULT_PATH`) and at runtime via `MOS_CLANG=/app/toolchain/bin/mos-common-clang`.
- **SDL3, OpenSSL & FFmpeg:** Provided directly by the `org.freedesktop.Platform` `26.08` runtime rather than built or fetched in the manifest (`-DUSE_SYSTEM_SDL3=ON`, `-DUSE_SYSTEM_OPENSSL=ON`, and `-DUSE_SYSTEM_FFMPEG=ON` for `libavcodec`, `libavformat`, `libswscale`, and `libavutil`).
- **dosfstools (`v4.2`):** Configured with `--sbindir=/app/bin --enable-compat-symlinks` so `mkfs.fat` is available on `PATH`, with `x-checker-data` tracking upstream releases.
- **mtools (`4.0.50`):** Configured with `--disable-floppyd --without-x` for FAT16 SD image manipulation (`mmd`, `mcopy`), with `x-checker-data` tracking upstream releases.
- **Python 3 Modules:** Defined in `flatpak/python3-modules.yml` (`mido==1.3.3` and `pillow==11.1.0` for `SDK.zip` generation tools), installed under `/app` and exposed via `PYTHONPATH=/app/lib/python3.14/site-packages`. (`Jinja2` and `packaging` were removed along with GLAD.)

Because `flatpak-builder` executes module builds offline, `sim_65c02` builds via `buildsystem: cmake-ninja` with `-DBUILD_UNIT_TESTS=OFF`, `-DBUILD_SDK_BUNDLE=ON`, `-DEMBED_SDK_ZIP=OFF`, `-DUSE_SYSTEM_SDL3=ON`, `-DUSE_SYSTEM_OPENSSL=ON`, `-DUSE_SYSTEM_FFMPEG=ON`, and `-DFETCHCONTENT_FULLY_DISCONNECTED=ON`. Passing `-DBUILD_SDK_BUNDLE=ON` with `-DEMBED_SDK_ZIP=OFF` builds `SDK.zip` (excluding `assets/screenshots/`) directly from the in-tree `sdk/`, `tools/`, and `assets/` directories and installs it externally to `/app/share/65c02-SIM/SDK.zip`. Its third-party `FetchContent` dependencies are declared as manifest sources under `_flatpak_deps/` and discovered automatically by `cmake/Dependencies.cmake` (`FETCHCONTENT_SOURCE_DIR_<DEP>`). The FFmpeg codec cascade works directly on `org.freedesktop.Platform//26.08` without `codecs-extra` or `libx264`.

### Flathub Auto-Updates & Metainfo Stamping

- **AppStream `<releases>` Stamping:** On Linux and Flatpak builds, `cmake/EmbeddedResources.cmake` invokes `cmake/embed_resource.py --mode metainfo` to stamp the current Git tag version and commit date into the generated `dev.manufloso.sim_65c02.metainfo.xml` installed by `cmake/FrontendTarget.cmake` (preserving the existing `<releases>` block when built outside a tagged Git checkout).
- **Flathub `x-checker-data`:** In `flatpak/dev.manufloso.sim_65c02.yml`, the main `sim_65c02` Git source declares `x-checker-data` (`type: git`, `tag-pattern: ^v([\d.]+)$`, `is-main-source: true`), and `dosfstools` / `mtools` track upstream releases with `x-checker-data`. `llvm-mos-sdk` intentionally omits `x-checker-data` so it stays synchronized with the pinned `llvm-mos` commit. `./build.sh --target flatpak` preserves the `sim_65c02` `x-checker-data` block when refreshing `tag:` and `commit:`.
- **CI Flathub Sync (`update-flathub`):** On tag releases (`refs/tags/`), the `update-flathub` job in `.github/workflows/release.yml` can automatically sync `flatpak/dev.manufloso.sim_65c02.yml` and `flatpak/python3-modules.yml` into `flathub/dev.manufloso.sim_65c02` via a Pull Request when the optional `FLATHUB_TOKEN` GitHub Secret is set (falling back cleanly to Flathub's `flatpak-external-data-checker` when unset).

### Sandbox Path Behavior

Inside a Flatpak sandbox, `/app/bin` is read-only. In `src/Frontend/Platform/PlatformUtils_Posix.cpp`, `GetAppConfigDirectory()` and `GetAppDataDirectory()` check whether `GetExecutableDirectory()` is writable (`access(..., W_OK) == 0`):

- **Read-only install (Flatpak / system prefix):** `config.ini` is stored in `$XDG_CONFIG_HOME/65c02-SIM` (falling back to `~/.config/65c02-SIM`), while runtime data—the extracted `SDK/` tree (`SDKInstaller::GetSDKDir()`), IDE `.app` build outputs (`output/apps`), and MIDI compilation artifacts (`tools/sid/build`, `output/midi`)—is written under `$XDG_DATA_HOME/65c02-SIM` (falling back to `~/.local/share/65c02-SIM`). `EnsurePlatformDependencies()` also switches the working directory to `GetAppDataDirectory()`.
- **Writable directory (portable/local builds):** Both functions return `GetExecutableDirectory()`, preserving side-by-side portable layout.

---

## CMake Presets

The repository defines native presets in `CMakePresets.json` (schema version 3, CMake 3.24+). You can invoke CMake directly without using `build.sh`:

```bash
# Configure using presets
cmake --preset linux-release
cmake --preset linux-debug
cmake --preset linux-relwithdebinfo
cmake --preset linux-release-native
cmake --preset windows-release
cmake --preset windows-debug

# Build using presets
cmake --build --preset linux-release -j$(nproc)
cmake --build --preset linux-debug -j$(nproc)
cmake --build --preset linux-relwithdebinfo -j$(nproc)
cmake --build --preset linux-release-native -j$(nproc)
cmake --build --preset windows-release -j$(nproc)
cmake --build --preset windows-debug -j$(nproc)
```

- **`linux-relwithdebinfo`**: Configures `RelWithDebInfo` in `build/relwithdebinfo` (Ninja) with `-O3` optimizations and debug symbols for profiling (`perf`, `valgrind`, `gdb`).
- **`linux-release-native`**: Configures `Release` in `build/release-native` (Ninja) with `ENABLE_NATIVE_ARCH=ON` (`-march=native -mtune=native`).

---

## Toolchain & Compiler Optimizations

### C++23 Standard

65c02-SIM is written in **modern C++23**. Configured in `cmake/CompilerOptions.cmake`:

```cmake
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
```

Modern C++ features utilized across the codebase include `std::span`, `std::expected`, multidimensional subscripts, nested namespaces, and enhanced constexpr algorithms.

### Mold Linker Integration

On Linux, `cmake/CompilerOptions.cmake` prefers the **mold** high-speed linker when present and enables Identical Code Folding (`-Wl,--icf=safe`). Static `libstdc++` linking is opt-in via `STATIC_LIBSTDCXX` (`OFF` by default on Linux; `ON` for the generic CI release binary) without `--whole-archive`:

```cmake
if(UNIX AND NOT EMSCRIPTEN)
    find_program(MOLD_PATH mold)
    if(MOLD_PATH)
        set(CMAKE_LINKER_TYPE MOLD)
        add_link_options("-fuse-ld=mold" "-Wl,--icf=safe")
    endif()
    if(STATIC_LIBSTDCXX)
        add_link_options("-static-libstdc++" "-static-libgcc")
    endif()
endif()
```

Additionally, `build.sh` automatically detects `mold` on Linux and passes `-DCMAKE_LINKER_TYPE=MOLD`.

Mold provides a 4x to 10x link-time acceleration over `gold` and `lld`, enabling virtually instantaneous incremental rebuilds when editing frontend or core code.

### ccache Acceleration & Precompiled Headers (PCH)

`ccache` is integrated at both the CMake level and inside `build.sh`:

```cmake
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
endif()
```

`build.sh` manages ccache cache invalidation and statistics:
- Sets `CCACHE_SLOPPINESS="pch_defines,time_macros"` to ensure compatibility with precompiled headers (`target_precompile_headers`).
- Caps maximum cache size at 15 GB (`ccache -M 15G`).
- Displays cache hit ratios after build completion via `ccache -s`.
- Clears cache counters on clean builds via `ccache -z`.
- **Frontend PCH (`SIM_65C02`)**: `cmake/FrontendTarget.cmake` precompiles `<imgui.h>` alongside core standard headers (`<cstdint>`, `<vector>`, `<string>`, `<string_view>`, `<memory>`, `<algorithm>`, `<functional>`, `<utility>`, `<array>`) via `target_precompile_headers(SIM_65C02 PRIVATE ...)`.

### Link-Time Optimization (LTO) & Compiler Flags

In `Release` and `RelWithDebInfo` configurations, `cmake/CompilerOptions.cmake` applies targeted codegen and linker flags across GCC, Clang, and Emscripten:
- **LTO Handling**:
  - **Native (GCC / Clang)**: Uses `check_ipo_supported()` (`CheckIPOSupported`) and sets `CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON` when supported.
  - **Emscripten (Wasm)**: Passes `-flto=full` in `CMAKE_C_FLAGS_RELEASE`, `CMAKE_CXX_FLAGS_RELEASE`, and Release link options.
- **Common Optimization Flags (`Release` & `RelWithDebInfo`)**: `-O3 -ffunction-sections -fdata-sections -fno-math-errno -fno-trapping-math`, plus `-fno-plt` on Linux ELF (`UNIX AND NOT APPLE AND NOT EMSCRIPTEN`).
- **Release-Only Flags**: `-DNDEBUG -fomit-frame-pointer` and native linker flags `-Wl,-O3 -Wl,--as-needed -Wl,--gc-sections -s` (`-Wl,--gc-sections` in `RelWithDebInfo`).
- **Alignment & Visibility**: `-fvisibility=hidden -fvisibility-inlines-hidden` (non-Windows). `-falign-functions=32 -falign-loops=32 -falign-jumps=32` is scoped exclusively to `65c02_core` (GCC, without `-falign-labels=32`) so hot emulation loops stay cache-line aligned without inflating frontend code size.
- **Size Optimization for UI & Third-Party Targets**: `-Os` is applied to `imgui_lib`, `ImGuiFileDialog`, `TextEditor`, and fetched `miniz` to keep binary size small with no emulation-loop cost.

### Opt-In Architecture & PGO Options

`cmake/CompilerOptions.cmake` exposes three opt-in optimization controls (all `OFF` by default):

| Option | Values | Effect |
|---|---|---|
| `ENABLE_NATIVE_ARCH` | `OFF` (default) / `ON` | Adds `-march=native -mtune=native` on GCC/Clang for non-cross native builds. |
| `ENABLE_WASM_SIMD` | `OFF` (default) / `ON` | Adds `-msimd128` for Emscripten WebAssembly builds. |
| `PGO_MODE` | `OFF` (default), `GENERATE`, `USE` | Enables Profile-Guided Optimization (`-fprofile-generate` or `-fprofile-use`, plus `-fprofile-correction` on GCC). |

---

## Dependency Resolution (`Dependencies.cmake`)

External libraries are fetched and built automatically during the first CMake run via `FetchContent`. Network updates are locked (`FETCHCONTENT_UPDATES_DISCONNECTED ON`) to ensure deterministic rebuilds. OpenGL 3.3 Core / GLES functions are resolved via the native in-tree `GLLoader` without requiring GLAD or Jinja2.

### CMake Dependency & Feature Options

| Option | Default | Effect |
|---|---|---|
| `USE_SYSTEM_SDL3` | `AUTO` | Uses system SDL3 when found; otherwise falls back to fetching/building SDL3 via `FetchContent`. |
| `USE_SYSTEM_OPENSSL` | `AUTO` | Uses system OpenSSL on Unix when found, or **MbedTLS 3.6.5** on Windows / fallback (`cpp-httplib` TLS). |
| `ENABLE_FFMPEG` | `ON` | Enables video/audio and GIF recording support via FFmpeg. |
| `USE_SYSTEM_FFMPEG` | `ON` | `ON`: system FFmpeg via `pkg-config`. `CLI`: system `ffmpeg` binary via POSIX pipes. `AUTO`: system if found, else embedded BtbN runtime. `OFF`: embedded BtbN runtime (`FFmpegRuntime_Dynamic`). |
| `USE_SYSTEM_MINIZ` | `AUTO` | Uses system `miniz` when available; otherwise fetches `miniz` via `FetchContent` (compiled with `-Os`). |
| `EMBED_SDK_ZIP` | `OFF` (Linux/Flatpak) / `ON` (Windows) | Embeds `SDK.zip` in `.rodata` when `ON`; when `OFF`, loads it externally (`/app/share/65c02-SIM/SDK.zip` in Flatpak or `./SDK.zip` beside the binary on portable Linux builds). |
| `STATIC_LIBSTDCXX` | `OFF` (Linux) / `ON` (generic CI) | Links `libstdc++` statically (without `--whole-archive`); enabled for the generic cross-distro Linux release binary. |
| `BUILD_SDK_BUNDLE` | `OFF` | Builds `SDK.zip` (excluding `assets/screenshots/`) from `sdk/`, `tools/`, and `assets/` during the CMake build. |
| `BUILD_UNIT_TESTS` | `ON` | Builds the Google Test suite (`unit_tests`). |

| Dependency | Version / Branch | Purpose | Integration Method |
|---|---|---|---|
| **SDL3** | `release-3.4.20` | Audio callbacks, window creation, keyboard/mouse events | `AUTO`: system package or `FetchContent` fallback |
| **Dear ImGui** | `v1.93.0` | Dockable GUI panels, memory editor, debugger windows | `FetchContent` static library (`imgui_lib`, `-Os`) |
| **ImGuiFileDialog** | `v0.6.8` | Cross-platform file picker modal dialogs | `FetchContent` (`-Os`) + `patch_imguifiledialog.cmake` (clipper fix) |
| **ImGuiColorTextEdit**| `ca2f9f1462e3b60e56351bc466acda448c5ea50d` | In-app assembly and script code editor | `FetchContent` (`-Os`) + `patch_imguicolortextedit.cmake` |
| **nlohmann/json** | `v3.12.0` | Cartridge manifests, profiler export, configuration JSON | `FetchContent` (header-only archive) |
| **Miniz** | `3.1.2` | ZIP cartridge decompression and save-state compression | `AUTO`: system package or `FetchContent` (`-Os`) |
| **ASIO** | `asio-1-39-0` | Standalone asynchronous I/O for ESP8266 Wi-Fi emulation | `FetchContent` (`ASIO_STANDALONE`) |
| **cpp-httplib** | `v0.66.0` | HTTP/HTTPS client for online update checks and web assets | `FetchContent` + MbedTLS / OpenSSL TLS support |
| **MbedTLS / OpenSSL** | `mbedtls-3.6.5` / System | TLS encryption for HTTP client | `AUTO`: System OpenSSL on Unix, static `FetchContent` MbedTLS on Windows / fallback |
| **Google Test** | `v1.18.0` | Unit testing framework (`GTest::gtest_main`) | `FetchContent` |
| **LLVM-MOS SDK** | `v23.4.0` | Embedded C compiler toolchain (`mos-clang`) for 6502 | `FetchContent` / System compiler detection |
| **FFmpeg** | `8.1.3` / BtbN latest | Video/audio recording and GIF export | `ON`: system `pkg-config` (default), `CLI`: system `ffmpeg` via POSIX pipes, `AUTO`: system or BtbN, `OFF`: embedded BtbN runtime (`FFmpegRuntime_Dynamic`) |

---

## Embedded Resources Pipeline

The build system utilizes a custom Python utility (`cmake/embed_resource.py`), invoked via `cmake/EmbeddedResources.cmake`, to package static assets directly into the C++ binary:

1. **CRT Shaders (`CRTShaders.h`):** Vertex and fragment GLSL shaders (`crt.vert`, `crt.frag`) are converted into string constants.
2. **Icons (`IconPixels.h` & `resource.rc`):** Application artwork is generated by a pure-Python PNG/ICO pipeline inside `cmake/embed_resource.py` (without external ImageMagick, `rsvg-convert`, or Pillow dependencies during the C++ build), storing zlib-compressed RGBA pixel data for SDL3 window icons alongside native Windows resource files.
3. **LLVM-MOS Compiler VFS (`embedded_llvm_mos.h`):** On desktop builds, standard library headers, runtime libraries (`sdk/src/Libs`, `sdk/microdos/Libs`), linker scripts (`sdk/linker/link.ld`), and BIOS definitions (`sdk/linker/bios.s`) are embedded into a flat zlib-compressed `EmbeddedVfsEntry` `.rodata` table decompressed lazily via `miniz`, allowing the built-in IDE to compile 6502 C code out-of-the-box without requiring an external toolchain.
4. **Cascadia Mono Font (`CascadiaMono.cpp`):** Binary compressed TTF data stored zero-copy in `.rodata` and exposed via `GetCascadiaMonoCompressedTTF()` (`std::span<const uint8_t>`), decoded from Base85 to eliminate text-encoding bloat.
5. **SID Wavetables (`SIDWaveTables.cpp`):** High-precision precalculated wavetables for the MOS 6581/8580 SID sound generator.
6. **SDK Bundle (`sdk_zip.h` / external `SDK.zip`):** On Windows (`EMBED_SDK_ZIP=ON`), `SDK.zip` is packaged into `.rodata` exposed zero-copy via `GetSdkZipData()` (`std::span<const uint8_t>`). On Linux and Flatpak (`EMBED_SDK_ZIP=OFF`), `SDK.zip` is externalized (`/app/share/65c02-SIM/SDK.zip` in Flatpak, `./SDK.zip` beside the binary in portable Linux builds), and `assets/screenshots/` is excluded from the archive. When configuring CMake with `-DBUILD_SDK_BUNDLE=ON` (such as in Flatpak builds), CMake builds `SDK.zip` from `sdk/`, `tools/`, and `assets/` (excluding `assets/screenshots/`) if a pre-built archive is not present. At runtime, a unified missing/outdated SDK popup provides SHA-256 verification against `SDK.zip.sha256`, a link to the release download page, one-click auto-download, and ignore once / ignore permanently preferences stored under `[SDK]` in `config.ini`.
7. **AppStream Metainfo (`dev.manufloso.sim_65c02.metainfo.xml`):** On Linux and Flatpak builds, `cmake/embed_resource.py --mode metainfo` stamps the `<releases>` entry in the generated metainfo XML with the Git tag version and commit date at build time before installation.

The OpenGL frontend also disables unused default framebuffer attachments (`SDL_GL_DEPTH_SIZE = 0`, `SDL_GL_STENCIL_SIZE = 0`) to reduce GPU memory footprint.

---

## CI/CD Automation

Continuous Integration and Release Packaging are managed via **GitHub Actions** (`.github/workflows/release.yml`):
- **Triggers:** Execution runs on release version tags (`v*`) or via manual trigger (`workflow_dispatch`).
- **Pipeline Workflow:**
  1. **Minimal Core (`build-core-nsf`):** Runs on `ubuntu:22.04` (`glibc 2.35`) with `g++-14` and CMake >= 3.28 to compile the headless core executable for NSF sound execution.
  2. **SDK Packaging (`sdk`):** Generates toolchain libraries, includes MicroDOS, MSBasic, and packages `SDK.zip` (excluding `assets/screenshots/`) along with `SDK.zip.sha256`.
  3. **Linux Build (`build-linux`):** Runs on `ubuntu:22.04` (`glibc 2.35`) with `g++-14` and CMake >= 3.28 to produce a generic cross-distro Linux binary (`-DUSE_SYSTEM_SDL3=OFF -DUSE_SYSTEM_OPENSSL=ON -DUSE_SYSTEM_FFMPEG=CLI -DSTATIC_LIBSTDCXX=ON -DEMBED_SDK_ZIP=OFF`), runs unit tests via `ctest`, and outputs `output/SIM_65C02`.
  4. **Windows Cross-Build & Test (`build-windows`, `test-windows`):** Runs in a minimal `fedora:latest` container without RPM Fusion (`ucrt64-gcc ucrt64-gcc-c++ ucrt64-crt ucrt64-headers ucrt64-binutils ninja-build cmake ccache git tar xz unzip python3`), builds the standalone `SIM_65C02.exe`, and validates `unit_tests.exe` under Wine.
  5. **WebAssembly Deployment (`build-web`):** Installs `cc65 python3-pip zip dosfstools mtools ccache ninja-build` (plus `pillow` and `mido` for SDK tools; no `imagemagick`, `librsvg2-bin`, or `jq`), compiles the Wasm SPA, generates `roms.json` with Python 3 stdlib `json`, and deploys `output/web` to `gh-pages`.
  6. **Flatpak Bundles (`build-flatpak`):** Builds a multi-arch matrix (`x86_64` on `ubuntu-latest` and `aarch64` on `ubuntu-24.04-arm`) inside a privileged `fedora:latest` container with `org.freedesktop.Platform//26.08`, `org.freedesktop.Sdk//26.08`, and `org.flatpak.Builder`. Runs `./build.sh --target flatpak --local-sources` (including `desktop-file-validate`, `appstreamcli validate`, and `flatpak-builder-lint`) and packages `dev.manufloso.sim_65c02-x86_64.flatpak` and `dev.manufloso.sim_65c02-aarch64.flatpak`.
  7. **GitHub Release (`release`):** Attaches `SIM_65C02` (Linux), `SIM_65C02.exe` (Windows), `dev.manufloso.sim_65c02-x86_64.flatpak` (Flatpak x86_64), `dev.manufloso.sim_65c02-aarch64.flatpak` (Flatpak aarch64), `SDK.zip`, and `SDK.zip.sha256` to the GitHub release.
  8. **Wiki Synchronization (`update-wiki`):** Automatically syncs documentation from `wiki/` on the `master` branch to the live GitHub Wiki repository.
  9. **Flathub Manifest Sync (`update-flathub`):** Runs after `release` on version tags (`refs/tags/`). When the optional `FLATHUB_TOKEN` GitHub Secret is configured, it clones `flathub/dev.manufloso.sim_65c02`, copies `flatpak/dev.manufloso.sim_65c02.yml` and `flatpak/python3-modules.yml` with the tagged `tag` and `commit` SHA stamped on the `65c02-SIM` source, pushes `release/<tag>`, and opens a Pull Request against `master` if none is open; otherwise, it logs a notice and leaves tag tracking to Flathub's `flatpak-external-data-checker`.

### Pull Request CI (`.github/workflows/ci.yml`)

Every Pull Request is automatically validated before merge via **GitHub Actions** (`.github/workflows/ci.yml`):
- **Triggers & Concurrency:** Runs on all `pull_request` events (and manual `workflow_dispatch`) with read-only permissions (`contents: read`) and `cancel-in-progress: true` per PR to abort superseded runs.
- **Parallel Jobs:**
  1. **`build-linux`:** Compiles the Linux Release binary and Google Test suite in `ubuntu:22.04` (`g++-14`, `-DEMBED_SDK_ZIP=OFF`), runs `ctest --output-on-failure`, and compiles the minimal headless NSF runner (`-DBUILD_NSF_RUNNER_ONLY=ON`).
  2. **`build-windows`:** Cross-compiles `SIM_65C02.exe` and `unit_tests.exe` in `fedora:latest` (`ucrt64-gcc`, `-DEMBED_SDK_ZIP=OFF`).
  3. **`build-web`:** Compiles the WebAssembly target with Emscripten (`emcmake`).
- **Branch Protection:** To block Pull Request merges until compilation and tests pass, configure `build-linux`, `build-windows`, and `build-web` as **Required status checks** in the repository's GitHub Settings (*Branches* or *Rulesets*).
