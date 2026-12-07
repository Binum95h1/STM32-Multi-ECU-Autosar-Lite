#!/usr/bin/env bash
# Build both architectures with the R2D142 run configuration at -O0 and -Os.
set -euo pipefail

here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd -- "$here/../.." && pwd)"
autosar="$repo/hardware/r2d142"
baremetal="$repo/hardware/baremetal-r2-bm1"
out="$here/build/firmware"
mkdir -p "$out" "$here/build/results"

run_flags="$(python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); from release import flags_for; print(" ".join(flags_for("run")))' "$autosar/tools")"

build_project() {
    local project="$1"
    shift
    make -s -C "$project" clean > "$project/build.log" 2>&1
    if ! make -s -C "$project" all "$@" >> "$project/build.log" 2>&1; then
        tail -20 "$project/build.log" >&2
        return 1
    fi
}

for opt in O0 Os; do
    for pair in MAIN:main_autosar_f103c8_port ABS:abs_autosar_f103c8_can_r1 AIRBAG:airbag_mpu6050_beep_r2; do
        role="${pair%%:*}"
        source="${pair#*:}"
        project="$out/autosar/$opt/$role"
        mkdir -p "$project"
        cp -R "$autosar/cdp_code/$source/." "$project/"
        build_project "$project" "EXTRA_CFLAGS=$run_flags -$opt"
    done

    target="$out/baremetal/$opt"
    mkdir -p "$target"
    cp -R "$baremetal/common" "$baremetal/main_bm" "$baremetal/abs_bm" "$baremetal/airbag_bm" "$target/"
    for source in main_bm abs_bm airbag_bm; do
        build_project "$target/$source" "OPT=-$opt -g3"
    done
done

echo BUILD_ALL_PASS
find "$out" -name '*.elf' -print0 | sort -z | xargs -0 -r arm-none-eabi-size
