#!/usr/bin/env bash

# Runs the host-side tests. They need only g++, Node.js and ArduinoJson, and no clock.

set -euo pipefail

TEST_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
PROJECT_DIR=$(dirname -- "$TEST_DIR")
BUILD_DIR=$(mktemp -d)
trap 'rm -rf "$BUILD_DIR"' EXIT
failures=0

# ArduinoJson: the copy named by ARDUINOJSON_SRC, or the one PlatformIO installed for a firmware build.
arduinojson=${ARDUINOJSON_SRC:-}
for environment in ulanzi_debug ulanzi; do
    installed="$PROJECT_DIR/.pio/libdeps/$environment/ArduinoJson/src"
    if [[ -z $arduinojson && -d $installed ]]; then
        arduinojson=$installed
    fi
done

for test_file in "$TEST_DIR"/test_*.cpp; do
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

# The whole portable firmware on the platform in test/host/.
build_firmware_tests() {
    local flags=(-std=c++17 -g -O1 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-maybe-uninitialized
        -fsanitize=address,undefined -DDEBUG -DDEBUG_MEMORY "-DPROJECT_DIR=\"$PROJECT_DIR\""
        -I "$PROJECT_DIR/src" -I "$PROJECT_DIR/lib/Fonts" -I "$PROJECT_DIR/lib/Improv" -I "$TEST_DIR/host"
        -isystem "$arduinojson")
    mkdir "$BUILD_DIR/firmware"
    # shellcheck disable=SC2016  # expanded by the inner shell
    printf '%s\0' "$PROJECT_DIR"/src/*.cpp "$PROJECT_DIR"/lib/Improv/*.cpp "$TEST_DIR"/host/*.cpp |
        xargs -0 -n 1 -P "$(getconf _NPROCESSORS_ONLN)" bash -c \
            'dir=$0; file=${!#}; set -- "${@:1:$#-1}"; g++ "$@" -c "$file" -o "$dir/$(basename "$(dirname "$file")")-$(basename "$file").o"' \
            "$BUILD_DIR/firmware" "${flags[@]}" &&
        g++ -fsanitize=address,undefined -o "$BUILD_DIR/firmware_tests" "$BUILD_DIR"/firmware/*.o
}
if [[ ! -d $arduinojson ]]; then
    echo "SKIP: the firmware tests (ArduinoJson not found; build the firmware once)"
    if [[ -n ${CI:-} ]]; then
        failures=$((failures + 1))
    fi
elif ! build_firmware_tests || ! "$BUILD_DIR/firmware_tests"; then
    failures=$((failures + 1))
fi

if ! node --test "$TEST_DIR"/test_*.mjs; then
    failures=$((failures + 1))
fi

if ((failures)); then
    echo "$failures test group(s) failed." >&2
    exit 1
fi
echo "All tests passed."
