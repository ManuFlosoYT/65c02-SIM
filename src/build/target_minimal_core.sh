#!/bin/bash

run_cmake_configure -DBUILD_NSF_RUNNER_ONLY=ON
run_cmake_build

mkdir -p output
cp "$BUILD_DIR/SIM_65C02" output/ 2>/dev/null || true
echo "Minimal NSF core build completed in output/SIM_65C02"
