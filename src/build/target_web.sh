#!/bin/bash

EMSDK_DIR="emsdk_local"
if ! command -v emcmake >/dev/null 2>&1; then
    if [ ! -d "$EMSDK_DIR" ]; then
        echo "Emscripten SDK not found. Downloading to $EMSDK_DIR..."
        git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK_DIR"
        (
            cd "$EMSDK_DIR"
            ./emsdk install latest
            ./emsdk activate latest
        )
    fi
    echo "Activating Emscripten SDK..."
    # shellcheck disable=SC1091
    source "$EMSDK_DIR/emsdk_env.sh" > /dev/null 2>&1
fi

if ! command -v emcmake >/dev/null 2>&1; then
    echo "Error: Failed to activate Emscripten. Please try manual installation."
    exit 1
fi

mkdir -p "$BUILD_DIR"
run_cmake_configure --emcmake
run_cmake_build

mkdir -p output/web
cp "$BUILD_DIR/SIM_65C02.html" output/web/index.html 2>/dev/null || true
cp "$BUILD_DIR/SIM_65C02.js" output/web/ 2>/dev/null || true
cp "$BUILD_DIR/SIM_65C02.wasm" output/web/ 2>/dev/null || true
cp "$BUILD_DIR/SIM_65C02.worker.js" output/web/ 2>/dev/null || true
cp "src/Frontend/web/coi-serviceworker.js" output/web/ 2>/dev/null || true
cp "src/Frontend/Assets/65c02-sim.svg" output/web/favicon.svg 2>/dev/null || true

echo "Web build completed in output/web (index.html)"

mkdir -p output/web/roms/midi
mkdir -p output/web/roms/vram
[ -d "output/cartridge" ] && cp output/cartridge/*.65c output/web/roms/ 2>/dev/null || true
[ -d "output/rom" ] && cp output/rom/*.bin output/web/roms/ 2>/dev/null || true
[ -d "output/midi" ] && cp output/midi/*.65c output/web/roms/midi/ 2>/dev/null || true
[ -d "output/vram" ] && cp output/vram/*.65c output/web/roms/vram/ 2>/dev/null || true

echo "Generating structured roms.json..."
python3 -c '
import glob, json, os
data = {
    "roms": sorted(os.path.basename(p) for p in glob.glob("output/cartridge/*.65c")),
    "midis": sorted(os.path.basename(p) for p in glob.glob("output/midi/*.65c")),
    "vrams": sorted(os.path.basename(p) for p in glob.glob("output/vram/*.65c")),
}
with open("output/web/roms/roms.json", "w", encoding="utf-8") as f:
    json.dump(data, f, indent=2)
    f.write("\n")
'

if [ "$DO_RUN" = true ]; then
    PORT=8080
    echo "Starting local server at http://localhost:$PORT..."
    if command -v xdg-open > /dev/null; then
        xdg-open "http://localhost:$PORT" &
    elif command -v open > /dev/null; then
        open "http://localhost:$PORT" &
    fi
    if command -v npx > /dev/null; then
        npx -y serve output/web -l "$PORT"
    else
        python3 -m http.server "$PORT" --directory output/web
    fi
fi
