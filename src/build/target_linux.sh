#!/bin/bash

run_cmake_configure
run_cmake_build
print_ccache_stats

echo "Running unit tests (Linux)..."
ctest --test-dir "$BUILD_DIR" -j "$(nproc)" --output-on-failure

mkdir -p output
cp "$BUILD_DIR/SIM_65C02" output/ 2>/dev/null || true
echo "Linux build completed in output"
