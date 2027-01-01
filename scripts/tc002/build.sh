#!/usr/bin/env bash
# Builds the firmware for the Ulanzi TC002 (docs/tc002.md).
set -euo pipefail

cd "$(dirname -- "${BASH_SOURCE[0]}")/../.."

TOOLS=${TC002_TOOLS:-.pio/tc002}
kind=debug
web=true

usage() {
    echo "Usage: $0 [--release] [--no-web] [--install [address]]"
    echo "  default      Build the debug firmware in .pio/build/tc002_debug/"
    echo "  --release    Build the release firmware in .pio/build/tc002/"
    echo "  --no-web     Keep the settings page from the last build"
    echo "  --install    Install it on the clock at this address, uclock.lan by default"
    echo "The first build downloads a compiler (about 160 MB) and Mbed TLS to $TOOLS."
}

install=false
address=()
while (($#)); do
    case $1 in
        --release) kind=release ;;
        --no-web) web=false ;;
        --install)
            install=true
            if [[ ${2:-} && $2 != --* ]]; then
                address=("$2")
                shift
            fi
            ;;
        -h | --help)
            usage
            exit
            ;;
        *)
            usage >&2
            exit 2
            ;;
    esac
    shift
done

if [[ $kind == release ]]; then out=.pio/build/tc002; else out=.pio/build/tc002_debug; fi
mkdir -p "$TOOLS" "$out"

# Downloads $1, whose SHA-256 must be $2, and unpacks it as the directory $3.
fetch() {
    [[ -d $3 ]] && return
    echo "Downloading ${1##*/}..."
    local archive=$TOOLS/${1##*/}
    curl -fsSL --retry 3 -o "$archive" "$1"
    echo "$2  $archive" | sha256sum --check --quiet
    rm -rf "$3.part"
    mkdir -p "$3.part"
    tar -xf "$archive" -C "$3.part" --strip-components=1
    rm "$archive"
    mv "$3.part" "$3"
}

# The clock's system has glibc 2.30, which is what this compiler comes with.
fetch https://developer.arm.com/-/media/Files/downloads/gnu-a/9.2-2019.12/binrel/gcc-arm-9.2-2019.12-x86_64-arm-none-linux-gnueabihf.tar.xz \
    51bbaf22a4d3e7a393264c4ef1e45566701c516274dde19c4892c911caa85617 "$TOOLS/gcc"
fetch https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2 \
    bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b "$TOOLS/mbedtls"

# As test/run_tests.sh: the copy named by ARDUINOJSON_SRC, or the one of a TC001 build.
json=${ARDUINOJSON_SRC:-}
if [[ ! $json ]]; then
    for candidate in .pio/libdeps/*/ArduinoJson/src; do
        [[ -f $candidate/ArduinoJson.h ]] && json=$candidate && break
    done
fi
if [[ ! $json ]]; then
    fetch https://github.com/bblanchon/ArduinoJson/archive/refs/tags/v7.4.3.tar.gz \
        a2a8a277fc3cd0404499199bf1468682ea3688f354be0eaf6af8648366911257 "$TOOLS/ArduinoJson"
    json=$TOOLS/ArduinoJson/src
fi

if $web; then
    node web/emulator/build.mjs --clock tc002 --json "$json"
    node web/build.mjs --clock tc002
    node web/build.mjs >/dev/null  # The icon and the time zones, which are the same for every clock.
fi

make --no-print-directory -s -j"$(nproc)" -f scripts/tc002/Makefile \
    CROSS="$TOOLS/gcc/bin/arm-none-linux-gnueabihf-" KIND=$kind OUT="$out" JSON="$json" \
    MBEDTLS="$TOOLS/mbedtls"
python3 scripts/tc002/package.py "$out"

if $install; then
    python3 scripts/tc002/install.py --files "$out" "${address[@]}"
fi
