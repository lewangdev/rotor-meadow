#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p ../../build
target=../../build/meadow-count.elf
cc="${RV_CC:-riscv32-esp-elf-gcc}"
sim="${RV_QEMU:-qemu-system-riscv32}"
"$cc" -march=rv32imc_zicsr -mabi=ilp32 -O3 -mno-relax -msmall-data-limit=0 \
    -nostdlib -ffunction-sections -fdata-sections -I../../main -I../../components/bsp/src \
    perf.c ../../main/{flight,scene}.c ../../main/terrain.c ../../main/{grove,airframe}.c ../../components/bsp/src/bsp_display_rounding.c \
    -Wl,--gc-sections,--wrap=terrain,--wrap=grove,--wrap=airframe,-T,link.ld -lc -lgcc -o "$target"
python3 - "$sim" "$target" <<'PY'
import subprocess,sys
subprocess.run([sys.argv[1],'-M','virt','-bios','none','-kernel',sys.argv[2],'-icount','shift=0','-nographic','-nodefaults','-semihosting'],check=True,timeout=8,stderr=subprocess.STDOUT)
PY
