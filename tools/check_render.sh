#!/usr/bin/env bash
# Run the complete loop at 60 time samples a second, irrespective of the LCD.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
flags=(-std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Imain)
"${CC:-cc}" "${flags[@]}" tools/preview.c main/{flight,scene,terrain,airframe,grove}.c -o build/checked
build/checked 0 1560 60 > /dev/null
"${CC:-cc}" "${flags[@]}" -Icomponents/bsp/src -Icomponents/bsp/include -Itests/bsp_stubs tests/test_panel.c components/bsp/src/bsp_display_rounding.c -o build/checked_panel
build/checked_panel
echo "Render sanitizers: PASS"
