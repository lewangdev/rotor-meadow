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
"${CC:-cc}" "${flags[@]}" -Icomponents/bsp/src tools/arcade.c main/{game,menu_motion,paint,flight,scene,terrain,airframe,grove,valley,sprites,sound}.c components/bsp/src/bsp_display_rounding.c -o build/checked_game
build/checked_game intro >/dev/null
build/checked_game skip >/dev/null
build/checked_game motion >/dev/null
build/checked_game screens >/dev/null
build/checked_game /dev/null >/dev/null
"${CC:-cc}" "${flags[@]}" tests/test_camera.c main/{game,menu_motion,paint,flight,scene,terrain,airframe,grove,valley,sprites}.c -o build/checked_camera
build/checked_camera
"${CC:-cc}" "${flags[@]}" tests/test_menu_motion.c main/menu_motion.c -o build/checked_motion
build/checked_motion
for suite in sound game; do
    "${CC:-cc}" "${flags[@]}" "tests/test_$suite.c" main/{sound,game,flight,scene,terrain,airframe,grove}.c -o "build/checked_$suite-tests"
    "build/checked_$suite-tests"
done
echo "Render sanitizers: PASS"
