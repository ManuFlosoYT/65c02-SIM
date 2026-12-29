<div align='center'>

<h1>65c02 emulator for the BenEater memory layout implementation</h1>
<br/>

# 🌐 [▶️ RUN IT ONLINE!](https://manufloso.dev/65c02-SIM/)

<br/>
<p>Emulated components: CPU, VIA, ACIA, SID, GPU, SD Card (SPI), ESP8266 (Wi-Fi), 32KB RAM, 32KB ROM, 7,5KB VRAM (6,25KB usable by CPU)</p>

<h4> <span> · </span> <a href="https://github.com/ManuFlosoYT/65c02-SIM/wiki"> Documentation </a> <span> · </span> <a href="https://github.com/ManuFlosoYT/65c02-SIM/issues"> Report Bug </a> <span> · </span> <a href="https://github.com/ManuFlosoYT/65c02-SIM/issues"> Request Feature </a> </h4>

[![Build and Release](https://img.shields.io/github/actions/workflow/status/manuflosoyt/65c02-SIM/release.yml?style=for-the-badge&logo=github&label=Build%20and%20Release)](https://github.com/manuflosoyt/65c02-SIM/actions)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg?style=for-the-badge&logo=c%2B%2B)](https://en.cppreference.com/w/cpp/23)
[![CMake](https://img.shields.io/badge/CMake-3.28+-064F8C?style=for-the-badge&logo=cmake&logoColor=white)](https://cmake.org/)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg?style=for-the-badge)](https://opensource.org/licenses/MIT)
[![WebAssembly](https://img.shields.io/badge/WebAssembly-Emscripten-654FF0?style=for-the-badge&logo=webassembly&logoColor=white)](https://webassembly.org/)
[![Platform](https://img.shields.io/badge/Platform-Linux%20%7C%20Windows%20%7C%20Web-lightgrey?style=for-the-badge)](https://github.com/ManuFlosoYT/65c02-SIM/)

</div>

## Key Features

- **Accurate Hardware Simulation:** Emulates the 65C02 CPU and a suite of peripherals (VIA, ACIA, SID, GPU, SD Card, ESP8266) with cycle-accurate timings.
- **Integrated IDE & Debugger:** Includes a built-in code editor, assembler, memory profiler, and an advanced breakpoint system (Time-Travel Debugging included).
- **Cartridge System (.65c):** Package your ROMs, VRAM images, SD cards, and hardware configurations into a single distributable zip-based file.
- **Scripting Engine:** Automate tests, create TAS (Tool-Assisted Speedruns), and manipulate hardware states via the integrated scripting engine.
- **Headless Mode:** Run the emulator from the CLI for CI/CD pipelines without any GUI overhead.

## :toolbox: Getting Started

### :running: Run Pre-compiled Binaries

Go to releases and download the latest release (Flatpak, generic cross-distro Linux binary, or Windows executable) [here](https://github.com/ManuFlosoYT/65c02-SIM/releases). Linux and Flatpak builds use dynamic system linking for SDL3, OpenSSL, and FFmpeg (dramatically reducing executable size) and keep `SDK.zip` external with a built-in SHA-256-verified auto-download / outdated SDK prompt.

### :package: SDK

Each release includes an `SDK.zip` file containing everything needed to develop for the computer:

- `Binaries/`: Example C and Assembly programs.
- `Linker/`: Linker configurations and BIOS.
- `GPU/`: GPU assets and conversion tools.
- `SID/`: Sound assets and conversion tools.
- `compile-bin.sh`: Script to compile programs.
- `image-to-bin.sh`: Script to convert images.
- `midi-to-bin.sh`: Script to convert MIDI files.

Compile and run assembly or C programs from `./sdk/` into the `output/rom` folder:

```bash
./sdk/scripts/compile-bin.sh <file>
```

_(Note: This tool automatically handles both `.s` and `.c` files, and also the special `eater` ROM target.)_

Convert images to VRAM binary format into the `output/vram` folder:

```bash
./sdk/scripts/image-to-bin.sh <file>
```

Convert MIDI or NSF files to SID assembly code into the `output/midi` or `output/nsf` folder:

```bash
./sdk/scripts/midi-to-bin.sh <file>
```

### :hammer_and_wrench: Build from Source

#### Prerequisites

On Linux, CMake links dynamically against system SDL3, OpenSSL, FFmpeg, and `miniz` when available (reducing executable size dramatically) and fetches any missing third-party dependencies (e.g., ImGui, SDL3 fallback on older distros, or MbedTLS 3.6.5 on Windows) automatically. Minimal host packages for native Linux builds:

- **Fedora (`dnf`, no RPM Fusion required):**
  ```bash
  sudo dnf install gcc-c++ cmake ninja-build mold ccache git tar xz python3 pkgconf-pkg-config SDL3-devel openssl-devel libavcodec-free-devel libavformat-free-devel libswscale-free-devel libavutil-free-devel
  ```
- **Ubuntu / Debian (`apt`):**
  ```bash
  sudo apt install g++ cmake ninja-build mold ccache git tar xz-utils python3 pkg-config libsdl3-dev libssl-dev libavcodec-dev libavformat-dev libswscale-dev libavutil-dev
  ```
- **Arch Linux (`pacman`):**
  ```bash
  sudo pacman -S --needed gcc cmake ninja mold ccache git tar xz python pkgconf sdl3 openssl ffmpeg
  ```
- **openSUSE (`zypper`):**
  ```bash
  sudo zypper install gcc-c++ cmake ninja mold ccache git tar xz python3 pkgconf-pkg-config SDL3-devel libopenssl-devel 'pkgconfig(libavcodec)' 'pkgconfig(libavformat)' 'pkgconfig(libswscale)' 'pkgconfig(libavutil)'
  ```

Optional target & SDK dependencies:
- **Windows Cross-Compilation (`--target win`):** MinGW-w64 UCRT64/x86_64 toolchain (`ucrt64-gcc-c++` on Fedora, `gcc-mingw-w64-x86-64` on Debian/Ubuntu, `mingw-w64-gcc` on Arch) + `unzip`.
- **WebAssembly (`--target web`):** Only `cmake`, `python3`, `git` (`ninja`/`ccache` recommended); `./build.sh --target web` auto-installs `emsdk_local/` if `emcmake` is missing.
- **SDK & Conversion Tools (`-DBUILD_SDK_BUNDLE=ON`):** `cc65`, `dosfstools`, `mtools`, `zip`, `pillow`, and `mido`.
- **Flatpak (`--target flatpak`):** `flatpak`, `flatpak-builder`, `desktop-file-utils`, `appstream`, and Flathub `26.08` runtime/SDK (`org.freedesktop.Platform//26.08`, `org.freedesktop.Sdk//26.08`, `org.flatpak.Builder`).

#### Compile and Run Locally

### 🌳 Repository Architecture

This project uses a unified monorepo on the `master` branch containing all components in a single repository tree:

- **`src/`**: Core C++23 emulator, frontend, and unit tests.
- **`src/build/`**: Modular build helpers (`common.sh`, `deps_check.sh`, `target_*.sh`, `flatpak_sync.py`) orchestrated by `./build.sh`.
- **`sdk/`**: Libraries, BIOS, linker scripts, and build scripts for 6502 development (`sdk/msbasic/` for Microsoft BASIC and `sdk/microdos/` for MicroDOS).
- **`tools/`**: Python scripts and utilities for linker generation and data conversion.
- **`assets/`**: Audio, MIDI, NSF, screenshots, and VRAM files.
- **`wiki/`**: Documentation files synced to the GitHub Wiki.
- **`cmake/` & `flatpak/`**: CMake build modules and Flatpak packaging manifests.

#### Clone the project

**Linux (Bash):**
```bash
git clone https://github.com/ManuFlosoYT/65c02-SIM.git && cd 65c02-SIM
```

Compile directly with CMake:

```bash
cmake -B build && cmake --build build
```

Or use `./build.sh` (modularized under `src/build/`), which runs interactive dependency checks (with a `missing_dependencies.txt` fallback if packages cannot be installed interactively), configures `ninja`/`mold`/`ccache`, and runs unit tests. By default, it targets Linux:

```bash
./build.sh
```

You can also specify the target OS explicitly:

```bash
./build.sh --target linux
./build.sh --target win
./build.sh --target web
./build.sh --target flatpak
```

> *Note:* When building with CMake directly or via Flatpak, pass `-DBUILD_SDK_BUNDLE=ON` to build `SDK.zip` from source (`sdk/`, `tools/`, `assets/`) if a pre-built `SDK.zip` is not already present.

The parameters accepted by the script are divided according to their function:

---

### Build Modes (`BUILD_TYPE`)

* **`--debug`**: Sets the build type to `Debug` (output directory: `build/debug`).

> *Note:* If none specified, the default value is `Release`.

### Environment and CMake Control

* **`--clean`**: Completely removes the corresponding build directory before compiling.
* **`--reconfigure`**: Forces CMake to reconfigure the project even if a `CMakeCache.txt` file already exists.

## :wave: Contributing

Contributions are always welcome!

The entire UnitTests/ folder has been AI generated, sorry for the mess. 😅😅

## :handshake: Contact

@ManuFloso (discord)

Project Link: [https://github.com/ManuFlosoYT/65c02-SIM](https://github.com/ManuFlosoYT/65c02-SIM)

## :gem: Acknowledgements

Use this section to mention useful resources and libraries that you have used in your projects.

- [Ben Eater](https://github.com/beneater/msbasic)
- [Obelisk 6502](http://www.6502.org/users/obelisk/6502/reference.html)
- [Masswerk 6502](https://www.masswerk.at/6502/6502_instruction_set.html)

## :balance_scale: License & Copyright

The emulator source code (C++) in this repository is licensed under the **MIT License**.

However, this project includes historical software and derivative works that are subject to their own copyrights:

- **Microsoft BASIC (MSBASIC):** The assembly files located in `Linker/msbasic/` are derivative works of the original Microsoft BASIC for the 6502 (Copyright © 1977 Microsoft). These files are based on the restoration work by [mist64/msbasic](https://github.com/mist64/msbasic) and the adaptations by [Ben Eater](https://github.com/beneater/msbasic).
- **WozMon:** The file `wozmon.s` contains the source code for the Apple 1 System Monitor (WozMon), originally written by Steve Wozniak (Copyright © 1976 Apple Computer, Inc.).

These files are included for educational and preservation purposes to demonstrate the emulator's capabilities.
