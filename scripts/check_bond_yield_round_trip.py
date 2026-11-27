#!/usr/bin/env python3

"""Run the C++ bond YTM/dirty-price round-trip checker over every CSV row."""

import argparse
import subprocess
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument(
        "--checker",
        type=Path,
        default=Path("build/bond_round_trip_checker"),
    )
    parser.add_argument("--as-of", default="2026-11-26")
    parser.add_argument("--face-value", default="100")
    parser.add_argument("--frequency", default="1")
    args = parser.parse_args()

    command = [
        str(args.checker),
        str(args.input),
        args.as_of,
        args.face_value,
        args.frequency,
    ]
    completed = subprocess.run(command, check=False)
    return completed.returncode


if __name__ == "__main__":
    raise SystemExit(main())
