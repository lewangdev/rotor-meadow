#!/usr/bin/env bash
set -euo pipefail
repo_root="$(cd -- "$(dirname -- "$0")/.." && pwd)"
mode="${1:---all}"
export PYTHONDONTWRITEBYTECODE=1

usage() {
    echo "Usage: $0 [--all|--static|--firmware]" >&2
}

run_static_checks() (
    local test_dir
    test_dir="$(mktemp -d "${TMPDIR:-/tmp}/rotor-meadow.XXXXXX")"
    trap 'rm -rf -- "$test_dir"' EXIT
    compile() {
        local name="$1"
        shift
        "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O2 "tests/test_${name}.c" "$@" -o "$test_dir/$name"
        "$test_dir/$name"
    }
    compile panel -Imain -Icomponents/bsp/src -Icomponents/bsp/include -Itests/bsp_stubs components/bsp/src/bsp_display_rounding.c
    compile menu_motion -Imain main/menu_motion.c
    compile camera -Imain main/{game,menu_motion,paint,flight,scene,terrain,airframe,grove,valley,sprites}.c
    compile sound -Imain main/sound.c
    compile game -Imain main/{game,flight,scene,terrain,airframe,grove}.c
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O2 -Imain -Icomponents/bsp/src tools/arcade.c \
        main/{game,menu_motion,paint,flight,scene,terrain,airframe,grove,valley,sprites,sound}.c \
        components/bsp/src/bsp_display_rounding.c -o "$test_dir/campaign"
    "$test_dir/campaign"
    compile meadow -Imain -Icomponents/bsp/src components/bsp/src/bsp_display_rounding.c main/{flight,scene,terrain,airframe,grove}.c
    compile bsp_display_rounding -Icomponents/bsp/src components/bsp/src/bsp_display_rounding.c
    compile bsp_button -Itests/bsp_stubs -Icomponents/bsp/include
    compile bsp_battery -Itests/battery_stubs -Itests/bsp_stubs -Icomponents/bsp/include
    for suite in battery_profile verify_firmware archive_firmware; do
        python3 "tests/test_${suite}.py"
    done
    echo "Host tests: PASS"
)

run_firmware_checks() (
    local validation_build_dir

    if ! command -v idf.py >/dev/null 2>&1; then
        echo "ERROR: idf.py is not available; activate ESP-IDF 5.5.3 first." >&2
        return 1
    fi

    validation_build_dir="$(mktemp -d /tmp/ai-passport-firmware.XXXXXX)"
    trap 'case "${validation_build_dir}" in /tmp/ai-passport-firmware.*) rm -rf -- "${validation_build_dir}" ;; esac' EXIT

    SDKCONFIG_DEFAULTS="${repo_root}/sdkconfig.defaults" \
        idf.py -B "${validation_build_dir}" \
        -D "SDKCONFIG=${validation_build_dir}/sdkconfig" build
    idf.py -B "${validation_build_dir}" merge-bin \
        -o "${validation_build_dir}/FoloToy-AI-Passport-full.bin"
    python3 tools/verify_firmware.py "${validation_build_dir}"
    PYTHONDONTWRITEBYTECODE=1 python3 tools/archive_firmware.py create \
        "${validation_build_dir}" --archive-root "${repo_root}/build/firmware"
    mkdir -p "${repo_root}/build"
    install -m 0644 \
        "${validation_build_dir}/FoloToy-AI-Passport-full.bin" \
        "${repo_root}/build/FoloToy-AI-Passport-full.bin"
    echo "Firmware build: PASS"
)

cd "${repo_root}"
case "${mode}" in
    --all)
        run_static_checks
        run_firmware_checks
        ;;
    --static)
        run_static_checks
        ;;
    --firmware)
        run_firmware_checks
        ;;
    -h|--help)
        usage
        ;;
    *)
        usage
        exit 2
        ;;
esac
