#!/bin/sh
# Pocket Underground - builds and runs the core's unit tests on the host.
#
#   tests/run_tests.sh            the tests, with AddressSanitizer and UBSan
#   tests/run_tests.sh --shots    also writes screenshots to tests/out/
#
# Needs gcc (Linux or WSL). Two builds: the sanitised test run, and a strict
# compile of the core alone with the warnings that matter on the ESP32-S3
# (-Wdouble-promotion: the module symbol table has no double arithmetic).
set -eu
cd "$(dirname "$0")"
mkdir -p out
MAIN=../main
CORE="$MAIN/pu_util.c $MAIN/pu_input.c $MAIN/pu_gfx.c $MAIN/pu_save.c $MAIN/pu_json.c $MAIN/pu_profile.c $MAIN/pu_game.c
      $MAIN/pu_car.c $MAIN/pu_track.c $MAIN/pu_race.c $MAIN/pu_art.c $MAIN/pu_render.c $MAIN/pu_hud.c
      $MAIN/pu_pack.c $MAIN/pu_carart.c $MAIN/pu_ui.c"
WARN="-Wall -Wextra -Wpedantic -Wshadow -Wdouble-promotion -Wformat=2 -Wcast-align -Wstrict-prototypes -Werror"

# the core alone, as C99, no platform headers reachable but its own
gcc -std=c99 $WARN -O2 -fsyntax-only -I"$MAIN" $CORE

gcc -std=c99 $WARN -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
    -fno-sanitize-recover=undefined \
    -I"$MAIN" -I../platform/host $CORE ../platform/host/pu_host.c test_core.c -lm -o out/test_core
./out/test_core "$@"
