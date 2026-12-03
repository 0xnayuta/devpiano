#!/usr/bin/env python3
"""Clang strict-warning static gate for project sources.

Replays the WSL compile database with -fsyntax-only, so the Clang -Werror
configuration (ADR-018) is enforced for every translation unit without
producing build artifacts. This catches warnings MSVC does not emit, such as
-Wunused-function, -Wsign-conversion and -Wfloat-equal.

The database must be fresh: run `./scripts/dev.sh wsl-build --configure-only`
after adding or removing source files.
"""

import argparse
import concurrent.futures
import json
import os
import shlex
import subprocess
import sys
from pathlib import Path


def fail(message: str) -> "None":
    print(f"[clang-check ERROR] {message}", file=sys.stderr)
    raise SystemExit(1)


def main() -> int:
    parser = argparse.ArgumentParser(
        prog="clang-check",
        description="Compile every project source with the WSL Clang flags and -fsyntax-only.",
    )
    parser.add_argument("--build-dir", default="build-wsl-clang",
                        help="WSL build directory holding compile_commands.json (default: build-wsl-clang)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4,
                        help="Parallel compiler processes (default: CPU count)")
    args = parser.parse_args()

    if args.jobs < 1:
        fail("--jobs must be a positive integer")

    root = Path(__file__).resolve().parent.parent
    database = root / args.build_dir / "compile_commands.json"
    if not database.is_file():
        fail(f"missing {database}; run './scripts/dev.sh wsl-build --configure-only' first")

    try:
        entries = json.loads(database.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        fail(f"cannot parse {database}: {error}")

    project_sources = [
        entry for entry in entries
        if "/source/" in entry["file"] and entry["file"].endswith((".cpp", ".cc", ".cxx"))
    ]
    if not project_sources:
        fail(f"no project sources found in {database}; reconfigure the build directory")

    def check(entry: dict) -> tuple:
        command = entry.get("command") or shlex.join(entry["arguments"])
        arguments = shlex.split(command)
        replayed = []
        skip_next = False
        for argument in arguments:
            if skip_next:
                skip_next = False
                continue
            if argument == "-o":
                skip_next = True
                continue
            if argument == "-c":
                continue
            replayed.append(argument)
        replayed.append("-fsyntax-only")

        result = subprocess.run(replayed, cwd=entry["directory"], capture_output=True, text=True)
        return entry["file"], result.returncode, result.stderr

    failures = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as executor:
        for file_name, return_code, stderr in executor.map(check, project_sources):
            if return_code != 0:
                failures.append((file_name, stderr))

    print(f"[clang-check] {len(project_sources)} translation unit(s), {len(failures)} failed")
    for file_name, stderr in failures:
        relative = file_name.split("/source/")[-1]
        print(f"--- source/{relative}", file=sys.stderr)
        print(stderr.rstrip(), file=sys.stderr)

    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
