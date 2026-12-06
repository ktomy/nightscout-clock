#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
PROJECT_DIR=$(dirname -- "$SCRIPT_DIR")
CLANG_FORMAT=${CLANG_FORMAT:-clang-format}
FIX=false

usage() {
    echo "Usage: $0 [--fix]"
    echo "  default    Check the C++ files in src/ and test/ against .clang-format"
    echo "  --fix      Format them in place"
    echo "CI uses clang-format 21.1.8 (pipx install clang-format==21.1.8); other versions can"
    echo "format a few lines differently. Set CLANG_FORMAT to use another clang-format binary."
}

while (($#)); do
    case $1 in
        --fix)
            FIX=true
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

if ! command -v "$CLANG_FORMAT" >/dev/null; then
    echo "$CLANG_FORMAT not found. Install it, for example: pipx install clang-format==21.1.8" >&2
    exit 1
fi

cd "$PROJECT_DIR"
"$CLANG_FORMAT" --version

if [[ "$FIX" == true ]]; then
    find src test -type f \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 "$CLANG_FORMAT" -i
    exit
fi

# Prints each line that differs from the formatter's output.
if ! find src test -type f \( -name '*.cpp' -o -name '*.h' \) -print0 |
    xargs -0 "$CLANG_FORMAT" --dry-run --Werror; then
    echo "Formatting differs from .clang-format." >&2
    echo "Run scripts/check_format.sh --fix and commit the result." >&2
    exit 1
fi
echo "All C++ files match .clang-format."
