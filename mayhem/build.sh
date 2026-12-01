#!/usr/bin/env bash
#
# mayhem/build.sh — build implot3d's fuzz harnesses, their standalone reproducers and the selftest oracle.
#
# implot3d is three drop-in sources (implot3d.cpp, implot3d_items.cpp, implot3d_meshes.cpp) with no build
# system of its own; its only dependency, Dear ImGui v1.93.0, is pre-built (uninstrumented) in the image
# at /opt/toolchains/deps/imgui-1.93.0 (mayhem/Dockerfile). Three builds of the implot3d sources:
#   build-fuzz/        $SANITIZER_FLAGS $DEBUG_FLAGS + libFuzzer coverage  -> /mayhem/<target>
#   build-standalone/  $SANITIZER_FLAGS $DEBUG_FLAGS                       -> /mayhem/<target>-standalone
#   build-test/        normal flags (-O2), no sanitizers                   -> /mayhem/implot3d_selftest
# All build dirs match upstream's `build*/` .gitignore entry, so `git clean -ffdX` removes them.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

IMGUI=/opt/toolchains/deps/imgui-1.93.0
[ -f "$IMGUI/lib/libimgui.a" ] || { echo "missing $IMGUI/lib/libimgui.a (built by mayhem/Dockerfile)" >&2; exit 1; }

cd "$SRC"
SOURCES=(implot3d implot3d_items implot3d_meshes)
TARGETS=(fuzz_plot_items fuzz_plot_surface_mesh fuzz_plot_axes)
INC=(-I"$SRC" -I"$IMGUI/include")
STD=-std=c++17

# libFuzzer edge coverage on the implot3d objects that go into the libFuzzer binaries.
FUZZ_COV=-fsanitize=fuzzer-no-link
mkdir -p build-fuzz build-standalone build-test

# 1) Compile the implot3d sources for the three builds, in parallel.
compile() {  # <outdir> <flags...>
    local out="$1"; shift
    for s in "${SOURCES[@]}"; do
        printf '%s\0' "$CXX $STD $* ${INC[*]} -c $SRC/$s.cpp -o $out/$s.o"
    done
}
{
    compile build-fuzz "$SANITIZER_FLAGS $DEBUG_FLAGS $FUZZ_COV"
    compile build-standalone "$SANITIZER_FLAGS $DEBUG_FLAGS"
    compile build-test "-O2 $COVERAGE_FLAGS"
} | xargs -0 -P "$MAYHEM_JOBS" -I{} bash -c '{}'

# 2) Harnesses: libFuzzer binary + standalone reproducer, both with LSan turned off at build time.
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build-standalone/standalone_main.o
$CXX $STD $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build-standalone/lsan_off.o
for t in "${TARGETS[@]}"; do
    printf '%s\0' \
        "$CXX $STD $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE ${INC[*]} mayhem/harnesses/$t.cpp build-fuzz/implot3d.o build-fuzz/implot3d_items.o build-fuzz/implot3d_meshes.o build-standalone/lsan_off.o $IMGUI/lib/libimgui.a -o $SRC/$t" \
        "$CXX $STD $SANITIZER_FLAGS $DEBUG_FLAGS ${INC[*]} mayhem/harnesses/$t.cpp build-standalone/standalone_main.o build-standalone/implot3d.o build-standalone/implot3d_items.o build-standalone/implot3d_meshes.o build-standalone/lsan_off.o $IMGUI/lib/libimgui.a -o $SRC/$t-standalone"
done | xargs -0 -P "$MAYHEM_JOBS" -I{} bash -c '{}'

# 3) Functional oracle (normal flags, no sanitizers): known-answer checks run by mayhem/test.sh.
$CXX $STD -O2 $COVERAGE_FLAGS "${INC[@]}" mayhem/harnesses/implot3d_selftest.cpp \
    build-test/implot3d.o build-test/implot3d_items.o build-test/implot3d_meshes.o "$IMGUI/lib/libimgui.a" \
    -o "$SRC/implot3d_selftest"

for t in "${TARGETS[@]}"; do ls -l "$SRC/$t" "$SRC/$t-standalone"; done
ls -l "$SRC/implot3d_selftest"
