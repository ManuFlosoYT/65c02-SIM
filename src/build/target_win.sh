#!/bin/bash

run_cmake_configure -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake
run_cmake_build
print_ccache_stats

echo "Running unit tests (Windows/Wine)..."
if command -v wine >/dev/null 2>&1; then
    wine "./$BUILD_DIR/unit_tests.exe"
else
    echo "Wine not found, skipping unit tests."
fi

mkdir -p output
cp "$BUILD_DIR/SIM_65C02.exe" output/ 2>/dev/null || true
echo "Windows build completed in output"
