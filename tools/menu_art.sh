#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -Imain tools/menu_art.c \
    main/{flight,scene,terrain,grove}.c -o build/menu_art
build/menu_art > build/menu.inc
mv build/menu.inc main/menu.inc
