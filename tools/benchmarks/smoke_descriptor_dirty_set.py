#!/usr/bin/env python3
"""Run short correctness-only smoke workloads against a built dirty-set benchmark."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from run_descriptor_dirty_set import (
    BENCHMARK_WORKLOADS,
    CANDIDATES,
    RunnerError,
    invoke,
)


def positive_int(value: str) -> int:
    try:
        number = int(value, 10)
    except ValueError as error:
        raise argparse.ArgumentTypeError("must be an integer") from error
    if number < 256 or number > 0xFFFFFFFF:
        raise argparse.ArgumentTypeError("must be between 256 and 2^32-1")
    return number


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--benchmark", required=True, type=Path)
    parser.add_argument("--slots", type=positive_int, default=1024)
    parser.add_argument("--operations", type=positive_int, default=3000)
    parser.add_argument("--timeout-seconds", type=float, default=60.0)
    args = parser.parse_args(argv)

    if not args.benchmark.is_file():
        parser.error(f"benchmark executable does not exist: {args.benchmark}")
    if args.slots % 2:
        parser.error("--slots must be even for the controlled half-full Take workload")
    if args.timeout_seconds <= 0:
        parser.error("--timeout-seconds must be positive")

    executable = args.benchmark.resolve()
    for candidate in CANDIDATES:
        for workload in BENCHMARK_WORKLOADS:
            result = invoke(
                executable,
                candidate,
                workload,
                12345,
                args.slots,
                args.operations,
                args.timeout_seconds,
            )
            if not result["correct"]:
                raise RunnerError(
                    f"oracle failed for {candidate}/{workload}: {result['failed_cases']} failed cases"
                )
            print(f"PASS {candidate}/{workload}")

    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except RunnerError as error:
        print(f"descriptor benchmark smoke: {error}", file=sys.stderr)
        raise SystemExit(2)
