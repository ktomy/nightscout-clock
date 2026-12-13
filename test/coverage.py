#!/usr/bin/env python3
"""Prints how much of src/ the firmware tests ran, from the files gcov left.

Called by test/run_tests.sh --coverage with the folder of the object files. With --missing, also prints
the lines that never ran.
"""

import argparse
import collections
import json
import pathlib
import subprocess

SOURCES = pathlib.Path(__file__).resolve().parent.parent / "src"


def read_lines(objects: pathlib.Path) -> dict[str, dict[int, int]]:
    """Per file of src/, how often each of its lines ran."""
    lines: dict[str, dict[int, int]] = collections.defaultdict(dict)
    for data in sorted(objects.glob("*.gcda")):
        output = subprocess.run(
            ["gcov", "--json-format", "--stdout", data.name],
            cwd=objects, check=True, capture_output=True, text=True).stdout
        for report in map(json.loads, filter(None, output.splitlines())):
            for file in report["files"]:
                path = pathlib.Path(file["file"])
                if SOURCES not in path.parents:
                    continue
                counts = lines[str(path.relative_to(SOURCES))]
                for line in file["lines"]:
                    number = line["line_number"]
                    counts[number] = counts.get(number, 0) + line["count"]
    return lines


def ranges(numbers: list[int]) -> str:
    spans: list[list[int]] = []
    for number in numbers:
        if spans and number == spans[-1][1] + 1:
            spans[-1][1] = number
        else:
            spans.append([number, number])
    return ", ".join(str(a) if a == b else f"{a}-{b}" for a, b in spans)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("objects", type=pathlib.Path)
    parser.add_argument("--missing", action="store_true")
    arguments = parser.parse_args()

    all_run = all_lines = 0
    for name, counts in sorted(read_lines(arguments.objects).items()):
        if not counts:
            continue
        missing = sorted(number for number, count in counts.items() if count == 0)
        run = len(counts) - len(missing)
        all_run += run
        all_lines += len(counts)
        print(f"{100 * run / len(counts):5.1f}%  {run:4} of {len(counts):4}  {name}")
        if arguments.missing and missing:
            print(f"        not run: {ranges(missing)}")
    print(f"{100 * all_run / all_lines:5.1f}%  {all_run:4} of {all_lines:4}  lines of src/")


if __name__ == "__main__":
    main()
