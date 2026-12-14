#!/usr/bin/env bash
# Like run.sh, use RV_CC and RV_QEMU to override executable paths.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p ../../build
target=../../build/arcade-count.elf
cc="${RV_CC:-riscv32-esp-elf-gcc}"
sim="${RV_QEMU:-qemu-system-riscv32}"
"$cc" -march=rv32imc_zicsr -mabi=ilp32 -O3 -mno-relax -msmall-data-limit=0 \
    -nostdlib -ffunction-sections -fdata-sections -I../../main \
    arcade.c ../../main/{game,paint,flight,scene,terrain,grove,airframe,sprites,valley}.c \
    -Wl,--gc-sections,--wrap=valley_flight,--wrap=combat_airframe,-T,link.ld -lc -lgcc -o "$target"
python3 - "$sim" "$target" <<'PY'
import subprocess, sys
subprocess.run([sys.argv[1], '-M', 'virt', '-bios', 'none', '-kernel', sys.argv[2],
                '-icount', 'shift=0', '-nographic', '-nodefaults', '-semihosting'],
               check=True, timeout=15, stderr=subprocess.STDOUT)
PY
