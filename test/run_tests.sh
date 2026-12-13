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

# The whole portable firmware on the platform in test/host/. src/*/ does not reach src/platform/esp32/.
build_firmware_tests() {
    local checks=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined)
    if [[ $mode == --coverage || $mode == --missing ]]; then
        checks=(-O0 --coverage -fprofile-update=atomic)
    fi
    local flags=(-std=c++17 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-maybe-uninitialized
        -Wno-dangling-reference "${checks[@]}" -DDEBUG -DDEBUG_MEMORY "-DPROJECT_DIR=\"$PROJECT_DIR\""
        -I "$PROJECT_DIR/src" -I "$PROJECT_DIR/lib/Fonts" -I "$PROJECT_DIR/lib/Improv" -I "$TEST_DIR/host"
        -isystem "$arduinojson")
    mkdir "$BUILD_DIR/firmware"
    # shellcheck disable=SC2016  # expanded by the inner shell
    printf '%s\0' "$PROJECT_DIR"/src/{,*/}*.cpp "$PROJECT_DIR"/lib/Improv/*.cpp "$TEST_DIR"/host/*.cpp |
        xargs -0 -n 1 -P "$(getconf _NPROCESSORS_ONLN)" bash -c \
            'dir=$0; file=${!#}; set -- "${@:1:$#-1}"; g++ "$@" -c "$file" -o "$dir/$(basename "$(dirname "$file")")-$(basename "$file").o"' \
            "$BUILD_DIR/firmware" "${flags[@]}" &&
        g++ "${checks[@]}" -o "$BUILD_DIR/firmware_tests" "$BUILD_DIR"/firmware/*.o
}
if [[ ! -d $arduinojson ]]; then
    echo "SKIP: the firmware tests (ArduinoJson not found; build the firmware once)"
    if [[ -n ${CI:-} ]]; then
        failures=$((failures + 1))
    fi
elif ! build_firmware_tests || ! "$BUILD_DIR/firmware_tests" "$filter"; then
    failures=$((failures + 1))
fi
case $mode in
    --coverage) "$TEST_DIR/coverage.py" "$BUILD_DIR/firmware" ;;
    --missing) "$TEST_DIR/coverage.py" --missing "$BUILD_DIR/firmware" ;;
esac

if [[ -z $mode ]] && ! node --test "$TEST_DIR"/test_*.mjs; then
    failures=$((failures + 1))
fi

if ((failures)); then
    echo "$failures test group(s) failed." >&2
    exit 1
fi
echo "All tests passed."
