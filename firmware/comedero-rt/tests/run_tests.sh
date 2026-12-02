#!/bin/sh
# Las 28 pruebas de la capa APP de comedero-firmware, sin cambios, contra la APP
# de este proyecto y su driver de botones (el de la cola con spinlock).
# Desde Windows (Git Bash):
#   MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu-24.04 -- sh /mnt/c/Users/gatom/OneDrive/Desktop/comedero-rt/tests/run_tests.sh
set -e
cd "$(dirname "$0")/.."
mkdir -p "$HOME/.cache/comedero-rt-tests"
gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
    -I src/bsp -I src/drv -I src/app -I tests \
    src/app/*.c src/drv/drv_buttons.c src/drv/drv_stepper_ramp.c \
    tests/fakes.c tests/test_app.c \
    -o "$HOME/.cache/comedero-rt-tests/test_app"
"$HOME/.cache/comedero-rt-tests/test_app"
