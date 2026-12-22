#!/bin/zsh
#
# Builds every app in apps/ and checks that they are usable on the board.
#
#   ./tools/build_apps.sh            all of them, apps and watchfaces
#   ./tools/build_apps.sh gemas      just one
#   ./tools/build_apps.sh face_agua  a watchface, from faces/ (v0.15.0)
#
# It does three things that get forgotten by hand:
#
#  1. Deletes build/so_objs before building. project_so() declares its objects
#     with DEPENDS on the .c alone, without tracking headers, so a change in
#     aos_app.h or aos_hal.h does NOT trigger a rebuild: 'idf.py so' relinks an
#     old object and announces "Build Shared Object" as if nothing were wrong.
#  2. Checks that the ABI number baked into the .so is the one the firmware
#     expects.
#  3. Checks that every undefined symbol of the .so is in the firmware's table,
#     since otherwise the app fails only when it is loaded on the board.
#
set -e

ROOT=${0:a:h:h}
source ~/esp/esp-idf/export.sh > /dev/null 2>&1

TABLE=$ROOT/components/aos_dynapp/aos_symbols.c
# The sync and the checks are shared with tools/build_apps.ps1 (Windows), so
# both platforms build and judge a module the same way.
SYNC_TOOL=$ROOT/tools/module_sync.py
CHECK_TOOL=$ROOT/tools/check_module.py

if [ ! -f $TABLE ] || ! grep -q ESP_ELFSYM_EXPORT $TABLE; then
    echo "The symbol table is empty. Run this first:"
    echo "  idf.py build && python3 tools/gen_symbols.py && idf.py build"
    exit 1
fi

# The app and the firmware share LVGL structures, and some of them change
# layout according to the configuration: lv_global_t has fields under
# "#if LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN" and under "#if LV_USE_FS_POSIX".
# If the two configurations do not match, every inline LVGL function the app
# compiles writes into the wrong field: silent corruption, which neither heap
# poisoning nor the stack watchpoint detects. Measured: it hung claudito and
# 2043 after a second of drawing correctly.
# That is why the apps' LVGL configuration is DERIVED from the firmware's.
# Since ESP-IDF 6 the C library is derived the same way: IDF 6 defaults a new
# project to Picolibc while the firmware keeps Newlib, and a module built with
# the other one does not even compile (tools/module_sync.py, docs/MODULE-ABI.md).
SYNC=$ROOT/build/aos_module_sync.defaults
if [ ! -f $ROOT/sdkconfig ]; then
    echo "$ROOT/sdkconfig is missing: run 'idf.py build' on the firmware first."
    exit 1
fi
mkdir -p $ROOT/build
python $SYNC_TOOL write --sdkconfig $ROOT/sdkconfig --output $SYNC || exit 1

apps=${@:-$(ls $ROOT/apps | grep -v '\.cmake$'; ls $ROOT/faces 2>/dev/null)}
# The compiler this ESP-IDF brings, to tell a build/ configured with another.
TOOLCHAIN_DIR=${$(command -v xtensa-esp32s3-elf-gcc):h}
problemas=0

for app in ${(z)apps}; do
    # a watchface lives in faces/ and exports aos_face_* instead (aos_watchface.h)
    dir=$ROOT/apps/$app
    kind=app
    if [ ! -d $dir/main ] && [ -d $ROOT/faces/$app/main ]; then
        dir=$ROOT/faces/$app
        kind=face
    fi
    [ -d $dir/main ] || continue
    echo "=== $app ==="
    cd $dir

    rm -rf build/so_objs
    # A new ESP-IDF brings a new compiler, and a build/ configured with the
    # old one stops at CMake ("Tool doesn't match supported version": every
    # app, the move to v5.5.7 on 2026-12-19), because CMake keeps the
    # compiler's path in its cache, the bootloader's too. When the cache names
    # another toolchain, the app is configured again; its sources are kept.
    if [ -n "$TOOLCHAIN_DIR" ] && [ -f build/CMakeCache.txt ] &&
       ! grep -qF "$TOOLCHAIN_DIR" build/CMakeCache.txt; then
        echo "  (another compiler than the one this build/ knew: configuring again)"
        rm -rf build/CMakeCache.txt build/CMakeFiles build/bootloader build/bootloader-prefix
    fi
    # The sdkconfig is only deleted when an option it shares with the
    # firmware (LVGL, C library) has gone stale: values already in an
    # sdkconfig win over SDKCONFIG_DEFAULTS, and regenerating it forces a full
    # rebuild of LVGL, which is several minutes per app.
    if ! python $SYNC_TOOL stale --sync $SYNC --app-sdkconfig sdkconfig; then
        rm -f sdkconfig
    fi
    # The first time an app is built there is no build/, and the idf log is
    # written inside it: without this, a new app fails with "no such file or
    # directory" and the message says nothing about what is really going on.
    mkdir -p $dir/build
    log=$dir/build/idf_so.log
    if ! idf.py -DSDKCONFIG_DEFAULTS="$dir/sdkconfig.defaults;$SYNC" so > $log 2>&1 ||
       ! grep -qE "Linking .*\.so completed" $log; then
        echo "  BUILD FAILED. Last lines of $log:"
        tail -12 $log | sed 's/^/    /'
        problemas=$((problemas + 1))
        continue
    fi

    so=$(ls build/*.so | head -1)

    # Entry points, ABI constant, every undefined symbol in the firmware
    # table, relocation types the loader handles, the firmware's C library,
    # no local paths. tools/check_module.py explains each check and its
    # history.
    if ! python $CHECK_TOOL --so $so --kind $kind --log $log --json build/module_check.json; then
        problemas=$((problemas + 1))
        continue
    fi
done

echo
if [ $problemas -eq 0 ]; then
    echo "Built. NOT INSTALLED YET: the new .so files are still in apps/*/build/"
    echo "  over wifi:  ./tools/install_apps.sh <board-ip>"
    echo "  by hand:    cp apps/*/build/*.so /Volumes/<sd>/apps/"
    echo "              cp faces/*/build/*.so /Volumes/<sd>/faces/   (watchfaces)"
    echo ""
    echo "  Without this step the board keeps running the old binaries, and the"
    echo "  symptom misleads: the firmware looks updated and the apps do not."
else
    echo "$problemas app(s) with problems"
    exit 1
fi
