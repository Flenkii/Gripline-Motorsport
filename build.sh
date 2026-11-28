#!/bin/sh
# Builds GriplineMotorsport.dll with zig (https://ziglang.org): sh build.sh [path to zig]
ZIG=${1:-zig}
cd "$(dirname "$0")"
"$ZIG" cc -target x86_64-windows-gnu -shared -O2 -s -Wall -Wextra -fno-builtin -fno-math-errno -fno-stack-protector \
  -fms-extensions -funwind-tables -o GriplineMotorsport.dll \
  src/gm_main.c src/gm_cockpit.c src/gm_overlay.c src/gm_paint.c src/gm_menu.c src/gm_keyboard.c src/gm_car.c \
  src/gm_telemetry.c -lkernel32 -luser32 -lgdi32
