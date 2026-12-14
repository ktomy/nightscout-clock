#!/usr/bin/env bash

# Runs the host-side tests. They need only g++, Node.js and ArduinoJson, and no clock.
#
#   test/run_tests.sh                       all tests
#   test/run_tests.sh --firmware [filter]   only the tests of the whole firmware in test/host/, or those
#                                           whose file or name contains the filter
#   test/run_tests.sh --coverage            those, and how much of src/ they ran; needs gcov and Python
#   test/run_tests.sh --missing             the same with the lines that did not run
#
# With UPDATE_GOLDEN=1, test/host/test_display.cpp writes its pictures again instead of comparing them.
# With SAVE_PICTURES=directory it also saves each picture there as a PPM file.

set -euo pipefail

TEST_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
PROJECT_DIR=$(dirname -- "$TEST_DIR")
BUILD_DIR=$(mktemp -d)
trap 'rm -rf "$BUILD_DIR"' EXIT
failures=0
mode=${1:-}
filter=
case $mode in
    "" | --coverage | --missing) ;;
    --firmware) filter=${2:-} ;;
    *)
        sed -n '5,11s/^# \{0,1\}//p' "$0" >&2
        exit 2
        ;;
esac

# ArduinoJson: the copy named by ARDUINOJSON_SRC, or the one PlatformIO installed for a firmware build.
arduinojson=${ARDUINOJSON_SRC:-}
for environment in ulanzi_debug ulanzi; do
    installed="$PROJECT_DIR/.pio/libdeps/$environment/ArduinoJson/src"
    if [[ -z $arduinojson && -d $installed ]]; then
        arduinojson=$installed
    fi
done

for test_file in "$TEST_DIR"/test_*.cpp; do
    [[ -z $mode ]] || break
    name=$(basename "$test_file" .cpp)
    if [[ ! -d $arduinojson ]] && grep -q '#include <ArduinoJson.h>' "$test_file"; then
        echo "SKIP: $name (ArduinoJson not found; build the firmware once)"
        # Nothing may be skipped unnoticed in CI.
        if [[ -n ${CI:-} ]]; then
            failures=$((failures + 1))
        fi
        continue
    fi
    if g++ -std=c++17 -Wall -Wextra -Werror -I "$PROJECT_DIR/src" ${arduinojson:+-isystem "$arduinojson"} -o "$BUILD_DIR/$name" "$test_file" &&
        "$BUILD_DIR/$name"; then
        echo "PASS: $name"
    else
        echo "FAIL: $name"
        failures=$((failures + 1))
    fi
done

# The whole portable firmware on the platform in test/host/, for a display of $1 pixels, which chooses the
# faces. src/*/ does not reach src/platform/tc001/.
build_firmware_tests() {
    local display=$1
    local objects=$BUILD_DIR/firmware-$display
    local checks=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined)
    if [[ $mode == --coverage || $mode == --missing ]]; then
        checks=(-O0 --coverage -fprofile-update=atomic)
    fi
    local flags=(-std=c++17 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-maybe-uninitialized
        -Wno-dangling-reference "${checks[@]}" -DDEBUG -DDEBUG_MEMORY "-DPROJECT_DIR=\"$PROJECT_DIR\""
        "-DMATRIX_WIDTH=${display%x*}" "-DMATRIX_HEIGHT=${display#*x}"
        -I "$PROJECT_DIR/src" -I "$TEST_DIR/host"
        -isystem "$arduinojson")
    mkdir "$objects"
    # shellcheck disable=SC2016  # expanded by the inner shell
    printf '%s\0' "$PROJECT_DIR"/src/{,*/,"faces/$display/"}*.cpp "$TEST_DIR"/host/*.cpp |
        xargs -0 -n 1 -P "$(getconf _NPROCESSORS_ONLN)" bash -c \
            'dir=$0; file=${!#}; set -- "${@:1:$#-1}"; g++ "$@" -c "$file" -o "$dir/$(basename "$(dirname "$file")")-$(basename "$file").o"' \
            "$objects" "${flags[@]}" &&
        g++ "${checks[@]}" -o "$BUILD_DIR/firmware_tests-$display" "$objects"/*.o
}
if [[ ! -d $arduinojson ]]; then
    echo "SKIP: the firmware tests (ArduinoJson not found; build the firmware once)"
    if [[ -n ${CI:-} ]]; then
        failures=$((failures + 1))
    fi
else
    for display in 32x8 52x16; do
        echo "The firmware with a display of $display pixels:"
        if ! build_firmware_tests "$display" || ! "$BUILD_DIR/firmware_tests-$display" "$filter"; then
            failures=$((failures + 1))
        fi
    done
fi
# The parts of src/platform/tc002/ that need only Linux, not the clock.
build_tc002_tests() {
    local platform=$PROJECT_DIR/src/platform/tc002
    g++ -std=c++17 -g -O1 -Wall -Wextra -Wno-unused-parameter -Wno-maybe-uninitialized -fsanitize=address,undefined -pthread \
        -DDATA_DIRECTORY="\"$BUILD_DIR/data\"" -DMATRIX_WIDTH=52 -DMATRIX_HEIGHT=16 -I "$PROJECT_DIR/src" \
        -I "$TEST_DIR/host" -isystem "$arduinojson" -o "$BUILD_DIR/tc002_tests" "$TEST_DIR"/tc002/*.cpp \
        "$TEST_DIR/host/Test.cpp" "$platform"/{Dhcp,Files,FirmwareSlots,HttpClient,Multipart}.cpp \
        "$platform"/{Processes,Slots,Socket,Supplicant,System,SystemNetwork,WebServer}.cpp \
        "$PROJECT_DIR"/src/utilities/{Sha,Text,Url}.cpp
}
if [[ -z $mode && -d $arduinojson && $(uname) == Linux ]]; then
    echo "The platform of the TC002:"
    if ! build_tc002_tests || ! "$BUILD_DIR/tc002_tests"; then
        failures=$((failures + 1))
    fi
fi
case $mode in
    --coverage) "$TEST_DIR/coverage.py" "$BUILD_DIR"/firmware-32x8 "$BUILD_DIR"/firmware-52x16 ;;
    --missing) "$TEST_DIR/coverage.py" --missing "$BUILD_DIR"/firmware-32x8 "$BUILD_DIR"/firmware-52x16 ;;
esac

if [[ -z $mode ]]; then
    for script in make_smooth_fonts make_smooth_sprites; do
        python3 "$PROJECT_DIR/scripts/$script.py" --check || failures=$((failures + 1))
    done
fi

if [[ -z $mode ]] && ! node --test "$TEST_DIR"/test_*.mjs; then
    failures=$((failures + 1))
fi

if ((failures)); then
    echo "$failures test group(s) failed." >&2
    exit 1
fi
echo "All tests passed."
