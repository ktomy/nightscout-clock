#!/usr/bin/env python3
"""Check that the repository and its changes carry no whitespace noise.

Every text file must be stored with LF line endings, have no trailing whitespace,
and end with exactly one newline.

The changes since the base must not contain a hunk that changes only whitespace:
reindented or rewrapped lines, added or removed blank lines, trailing whitespace,
or line endings. A commit listed in .git-blame-ignore-revs, such as one that
applies a formatter, may change only whitespace; the list is read from the
working tree, so the commit can be listed by a later commit of the same push.

The working tree is checked, uncommitted changes included. The base defaults to
where HEAD left origin/main; CI passes the pull request's base or the commit
before the push.
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
IGNORE_REVS_FILE = ".git-blame-ignore-revs"

# Code in which whitespace between tokens never carries meaning outside string literals.
TOKEN_CODE = re.compile(r"\.(c|cpp|h|hpp|js|mjs|cjs|css|json)$")
# Files in which indentation and line structure carry meaning.
LINE_STRUCTURED = re.compile(r"(\.(py|ya?ml|md|ini|toml)|(^|/)Makefile)$")

problems = []


def git(*args, check=True):
    result = subprocess.run(
        ["git", "-c", "core.quotePath=false", *args],
        cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace",
    )
    if check and result.returncode != 0:
        sys.exit(f"git {' '.join(args)} failed:\n{result.stderr}")
    return result


def report(path, line, message):
    problems.append(f"{path}:{line}: {message}")
    if os.environ.get("GITHUB_ACTIONS"):
        print(f"::error file={path},line={line}::{message}")


def check_files():
    listing = git("ls-files", "--eol", "-z", "--cached", "--others", "--exclude-standard").stdout
    for entry in filter(None, listing.split("\0")):
        info, path = entry.split("\t", 1)
        index_eol, worktree_eol, attributes = (info.split() + ["", "", ""])[:3]
        if "-text" in (index_eol, worktree_eol) or attributes == "attr/-text":
            continue
        if index_eol in ("i/crlf", "i/mixed"):
            report(path, 1, "stored with CRLF line endings: run git add --renormalize on it")
        file = ROOT / path
        if not file.is_file():
            continue
        data = file.read_bytes()
        if not data:
            continue
        for number, line in enumerate(data.split(b"\n"), 1):
            if line.rstrip(b"\r").endswith((b" ", b"\t")):
                report(path, number, "trailing whitespace")
        if not data.endswith(b"\n"):
            report(path, data.count(b"\n") + 1, "no newline at the end of the file")
        elif data.endswith(b"\n\n") or data.endswith(b"\n\r\n"):
            report(path, data.count(b"\n"), "blank lines at the end of the file")


def normalize(lines, path):
    if TOKEN_CODE.search(path):
        return re.sub(r"\s+", "", "\n".join(lines))
    if LINE_STRUCTURED.search(path):
        return [line.rstrip() for line in lines if line.strip()]
    return " ".join("\n".join(lines).split())


def check_diff(start, end):
    """Report the hunks between two commits (end None: the working tree) that change only whitespace."""
    args = ["diff", "--no-color", "--no-ext-diff", "--no-textconv", "-M", "--diff-filter=MR", "-U3", start]
    if end:
        args.append(end)
    path, old, new, changed, first_change, new_line = None, [], [], False, 0, 0

    def finish_hunk():
        if path and changed and normalize(old, path) == normalize(new, path):
            report(path, first_change, "this hunk changes only whitespace or line breaks: undo it")

    for line in git(*args).stdout.split("\n"):
        if line.startswith("diff --git "):
            finish_hunk()
            path, changed = None, False
        elif line.startswith("+++ "):
            path = line[6:].rstrip("\t") if line.startswith("+++ b/") else None
        elif line.startswith("@@"):
            finish_hunk()
            new_line = int(re.match(r"@@ -\S+ \+(\d+)", line).group(1))
            old, new, changed = [], [], False
        elif path is None or line.startswith("\\"):
            continue
        elif line.startswith("-"):
            old.append(line[1:])
            if not changed:
                changed, first_change = True, new_line
        elif line.startswith("+"):
            new.append(line[1:])
            if not changed:
                changed, first_change = True, new_line
            new_line += 1
        elif line.startswith(" "):
            old.append(line[1:])
            new.append(line[1:])
            new_line += 1
    finish_hunk()


def list_commits(base):
    """The commits from base to HEAD, oldest first, along the line of history that the changes were made on.

    That is the first parents, except at a merge that could have been a fast-forward: there the merged
    branch holds all the changes, and its commits may include ignored ones.
    """
    commits = []
    tip = "HEAD"
    while tip:
        line = git("rev-list", "--first-parent", "--parents", f"{base}..{tip}").stdout.splitlines()
        tip = None
        for commit, *parents in map(str.split, line):
            commits.append(commit)
            if len(parents) == 2:
                merged = git("rev-list", "--first-parent", parents[1]).stdout.split()
                if parents[0] in merged:
                    tip = parents[1]
                    break
    return commits[::-1]


def check_changes(base):
    ignore_file = ROOT / IGNORE_REVS_FILE
    ignored = set()
    if ignore_file.is_file():
        for line in ignore_file.read_text().splitlines():
            line = line.strip()
            if line and not line.startswith("#"):
                resolved = git("rev-parse", "--verify", "--quiet", f"{line}^{{commit}}", check=False)
                if resolved.returncode == 0:
                    ignored.add(resolved.stdout.strip())

    # The changes are checked in stretches between the ignored commits.
    start = base
    for commit in list_commits(base):
        if commit in ignored:
            check_diff(start, f"{commit}^")
            start = commit
    check_diff(start, None)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--base", help="the commit the changes are compared with (default: origin/main)")
    options = parser.parse_args()

    check_files()

    base_name = options.base or "origin/main"
    base = git("merge-base", base_name, "HEAD", check=False).stdout.strip()
    if base:
        check_changes(base)
    else:
        print(f"{base_name} shares no history with HEAD here, so only the files were checked.")

    if problems:
        if not os.environ.get("GITHUB_ACTIONS"):
            print("\n".join(problems), file=sys.stderr)
        print(f"{len(problems)} whitespace problem(s). See \"Pull request rules\" in CONTRIBUTING.md.",
              file=sys.stderr)
        return 1
    print("No whitespace problems.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
