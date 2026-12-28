#!/usr/bin/env python3
"""Run paired local DescriptorDirtySet microbenchmarks and emit v1 records.

The executable performs its own oracle preflight for every invocation. This
runner adds warm-up, counterbalanced candidate order, repeat collection, and
sanitized version-1 experiment records. It never reads title files or traces.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

SCHEMA_VERSION = "1.0.0"
BASELINE_COMMIT = "bc09bca77583ccc173b1b1d23dbddab2538ff29b"
CANDIDATES = ("atomic", "mutex")
WORKLOADS = ("sparse", "dense", "repeated-mark", "remove-heavy", "multi-writer-drainer")
CONTROLLED_DRAIN_WORKLOAD = "controlled-half-full-take"
BENCHMARK_WORKLOADS = WORKLOADS + (CONTROLLED_DRAIN_WORKLOAD,)
METRICS = {
    "operations_per_second": ("ops/s", "higher_is_better"),
    "take_latency_ns": ("ns", "lower_is_better"),
}
SHA_PATTERN = re.compile(r"^[0-9a-f]{40}$")


class RunnerError(RuntimeError):
    """A benchmark invocation or its output is invalid."""


def validate_commit(value: str, label: str) -> str:
    if not SHA_PATTERN.fullmatch(value):
        raise argparse.ArgumentTypeError(f"{label} must be a full lowercase 40-character commit SHA")
    return value


def pair_order(index: int) -> tuple[tuple[str, str], str]:
    """Return AB, BA, BA, AB counterbalancing and an auditable pair suffix."""
    if index % 4 in (0, 3):
        return (("atomic", "mutex"), "AB")
    return (("mutex", "atomic"), "BA")


def workload_identity(workload: str, seed: int, slots: int, operations: int) -> str:
    payload = json.dumps(
        {
            "workload": workload,
            "seed": None if workload in ("multi-writer-drainer", "controlled-half-full-take") else seed,
            "slots": slots,
            "operations": None if workload in ("multi-writer-drainer", "controlled-half-full-take") else operations,
            "generator": (
                "direct-half-full-fill-v1"
                if workload == "controlled-half-full-take"
                else (
                    "direct-unique-slot-stride-v1"
                    if workload == "multi-writer-drainer"
                    else "xorshift32-v1"
                )
            ),
        },
        sort_keys=True,
        separators=(",", ":"),
    ).encode("utf-8")
    seed_label = "not-applicable" if workload in ("multi-writer-drainer", "controlled-half-full-take") else str(seed)
    operations_label = "not-applicable" if workload in (
        "multi-writer-drainer", "controlled-half-full-take"
    ) else str(operations)
    return (
        f"synthetic:descriptor-dirty-set:{workload}:seed={seed_label}:slots={slots}:"
        f"operations={operations_label}:sha256:{hashlib.sha256(payload).hexdigest()}"
    )


def build_command(
    executable: Path,
    candidate: str,
    workload: str,
    seed: int,
    slots: int,
    operations: int,
    launcher: tuple[str, ...] = (),
) -> list[str]:
    if candidate not in CANDIDATES:
        raise RunnerError(f"unsupported candidate: {candidate}")
    if workload not in BENCHMARK_WORKLOADS:
        raise RunnerError(f"unsupported workload: {workload}")
    return [
        *launcher,
        str(executable),
        "--candidate",
        candidate,
        "--workload",
        workload,
        "--seed",
        str(seed),
        "--slots",
        str(slots),
        "--operations",
        str(operations),
    ]


def parse_benchmark_output(stdout: str, stderr: str = "") -> dict[str, Any]:
    lines = [line.strip() for line in stdout.splitlines() if line.strip()]
    if not lines:
        raise RunnerError(f"benchmark emitted no JSON output; stderr={stderr[-2000:]!r}")
    try:
        result = json.loads(lines[-1])
    except json.JSONDecodeError as error:
        raise RunnerError(f"benchmark output is not valid JSON: {error}; stderr={stderr[-2000:]!r}") from error
    if not isinstance(result, dict):
        raise RunnerError("benchmark JSON result must be an object")

    required = (
        "candidate",
        "workload",
        "correct",
        "failed_cases",
        "operation_count",
        "elapsed_ns",
        "operations_per_second",
        "take_latency_ns",
    )
    missing = [key for key in required if key not in result]
    if missing:
        raise RunnerError(f"benchmark JSON is missing fields: {', '.join(missing)}")
    if result["candidate"] not in CANDIDATES or result["workload"] not in BENCHMARK_WORKLOADS:
        raise RunnerError("benchmark reported an unknown candidate or workload")
    if not isinstance(result["correct"], bool):
        raise RunnerError("benchmark correct field must be boolean")
    for key in ("failed_cases", "operation_count", "elapsed_ns", "take_latency_ns"):
        value = result[key]
        if isinstance(value, bool) or not isinstance(value, int) or value < 0:
            raise RunnerError(f"benchmark {key} must be a non-negative integer")
    if result["operation_count"] <= 0 or result["elapsed_ns"] <= 0:
        raise RunnerError("benchmark operation count and elapsed time must be positive")
    if result["workload"] == CONTROLLED_DRAIN_WORKLOAD:
        if result["take_latency_ns"] <= 0 or result["operation_count"] != 1:
            raise RunnerError("controlled drain workload must report one timed Take with positive latency")
    elif result["take_latency_ns"] != 0:
        raise RunnerError("non-drain workloads must not report a secondary Take-latency measurement")
    throughput = result["operations_per_second"]
    if isinstance(throughput, bool) or not isinstance(throughput, (int, float)):
        raise RunnerError("benchmark operations_per_second must be numeric")
    if not math.isfinite(float(throughput)) or float(throughput) <= 0.0:
        raise RunnerError("benchmark operations_per_second must be finite and positive")
    if result["correct"] != (result["failed_cases"] == 0):
        raise RunnerError("benchmark correctness flag disagrees with failed_cases")
    return result


def invoke(
    executable: Path,
    candidate: str,
    workload: str,
    seed: int,
    slots: int,
    operations: int,
    timeout_seconds: float,
    launcher: tuple[str, ...] = (),
) -> dict[str, Any]:
    command = build_command(executable, candidate, workload, seed, slots, operations, launcher)
    try:
        completed = subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout_seconds,
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        raise RunnerError(f"could not complete {' '.join(command)}: {error}") from error
    if completed.returncode != 0:
        raise RunnerError(
            f"benchmark exited {completed.returncode}: {' '.join(command)}; "
            f"stdout={completed.stdout[-2000:]!r}; stderr={completed.stderr[-2000:]!r}"
        )
    result = parse_benchmark_output(completed.stdout, completed.stderr)
    if result["candidate"] != candidate or result["workload"] != workload:
        raise RunnerError("benchmark output candidate/workload does not match the requested invocation")
    return result


def _candidate_record(
    candidate_id: str,
    implementation_commit: str,
    source_review: str | None,
) -> dict[str, Any]:
    record: dict[str, Any] = {
        "id": candidate_id,
        "implementation_commit": implementation_commit,
        "source_admissible": bool(source_review and source_review.strip()),
    }
    if source_review is not None:
        reference = source_review.strip()
        if not reference:
            raise RunnerError(f"{candidate_id} source-review reference cannot be empty")
        record["source_provenance"] = {
            "repository": "HelaFaye/SixEra",
            "commit": implementation_commit,
            "port_record": reference,
        }
    return record


def make_record(
    *,
    experiment_id: str,
    workload: str,
    seed: int,
    slots: int,
    operations: int,
    environment_fingerprint: str,
    practical_threshold_percent: float,
    minimum_pairs: int,
    baseline_commit: str,
    candidate_commit: str,
    metric_name: str,
    baseline_source_review: str | None = None,
    candidate_source_review: str | None = None,
    pairs: list[tuple[str, dict[str, dict[str, Any]]]],
) -> dict[str, Any]:
    if metric_name not in METRICS:
        raise RunnerError(f"unsupported primary metric: {metric_name}")
    if metric_name == "take_latency_ns" and workload != CONTROLLED_DRAIN_WORKLOAD:
        raise RunnerError("Take latency records require the dedicated controlled drain workload")
    if metric_name == "operations_per_second" and workload == CONTROLLED_DRAIN_WORKLOAD:
        raise RunnerError("controlled drain workload must be recorded as Take latency only")
    unit, direction = METRICS[metric_name]
    candidate_commits = {
        "atomic": baseline_commit,
        "mutex": candidate_commit,
    }
    source_reviews = {
        "atomic": baseline_source_review,
        "mutex": candidate_source_review,
    }
    for candidate, reference in source_reviews.items():
        if reference is not None and not reference.strip():
            raise RunnerError(f"{candidate} source-review reference cannot be empty")
    runs: list[dict[str, Any]] = []
    for pair_id, results_by_candidate in pairs:
        for candidate in CANDIDATES:
            result = results_by_candidate[candidate]
            if result.get("workload") != workload or result.get("candidate") != candidate:
                raise RunnerError("paired result identity does not match its experiment record")
            correct = result["correct"]
            failed_cases = result["failed_cases"]
            measurement = result[metric_name]
            if isinstance(measurement, bool) or not isinstance(measurement, (int, float)):
                raise RunnerError(f"{candidate} has an invalid {metric_name} measurement")
            measurement = float(measurement)
            if not math.isfinite(measurement) or measurement <= 0:
                raise RunnerError(f"{candidate} {metric_name} must be finite and positive")

            runs.append(
                {
                    "pair_id": pair_id,
                    "candidate_id": "atomic-bitset" if candidate == "atomic" else "mutex-bitmap",
                    "valid": True,
                    "correctness": {
                        "status": "pass" if correct else "fail",
                        "required_tests": 1,
                        "passed_tests": 1 if correct else 0,
                        "failed_tests": 0 if correct else 1,
                        "oracle_id": (
                            "half-full-take-exact-order-v1"
                            if workload == "controlled-half-full-take"
                            else (
                                "unique-mark-exact-once-v1"
                                if workload == "multi-writer-drainer"
                                else "ordered-set-differential-v1"
                            )
                        ),
                    },
                    "measurements": {"primary": measurement},
                    "measured_samples": result["operation_count"] if metric_name == "operations_per_second" else 1,
                }
            )

    return {
        "schema_version": SCHEMA_VERSION,
        "experiment": {
            "id": experiment_id,
            "subsystem": "graphics.descriptor-dirty-set",
            "workload_id": workload_identity(workload, seed, slots, operations),
            "environment_fingerprint": environment_fingerprint,
            "primary_metric": {
                "name": metric_name,
                "unit": unit,
                "direction": direction,
            },
            "baseline_candidate_id": "atomic-bitset",
            "practical_threshold_percent": practical_threshold_percent,
            "minimum_pairs": minimum_pairs,
        },
        "candidates": [
            _candidate_record(
                "atomic-bitset", candidate_commits["atomic"], source_reviews["atomic"]
            ),
            _candidate_record(
                "mutex-bitmap", candidate_commits["mutex"], source_reviews["mutex"]
            ),
        ],
        "runs": runs,
    }


def positive_float(value: str) -> float:
    try:
        result = float(value)
    except ValueError as error:
        raise argparse.ArgumentTypeError("must be a number") from error
    if not math.isfinite(result) or result < 0.0:
        raise argparse.ArgumentTypeError("must be finite and non-negative")
    return result


def positive_int(value: str) -> int:
    try:
        result = int(value, 10)
    except ValueError as error:
        raise argparse.ArgumentTypeError("must be an integer") from error
    if result <= 0 or result > 0xFFFFFFFF:
        raise argparse.ArgumentTypeError("must be between 1 and 2^32-1")
    return result


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--benchmark",
        required=True,
        type=Path,
        help="Path to the benchmark executable or launcher wrapper's target executable",
    )
    parser.add_argument(
        "--launcher",
        help="Optional launcher executable placed before the benchmark path (for example FEXInterpreter or Proton)",
    )
    parser.add_argument(
        "--launcher-arg",
        action="append",
        default=[],
        help="Argument passed to the launcher before the benchmark path; repeat for multiple arguments (for example run)",
    )
    parser.add_argument("--output-dir", required=True, type=Path, help="Local directory for sanitized JSON records")
    parser.add_argument("--candidate-commit", required=True, type=lambda x: validate_commit(x, "candidate commit"))
    parser.add_argument("--baseline-commit", default=BASELINE_COMMIT, type=lambda x: validate_commit(x, "baseline commit"))
    parser.add_argument(
        "--baseline-source-review",
        help="sanitized reference to a completed baseline provenance review; omitted means ineligible",
    )
    parser.add_argument(
        "--candidate-source-review",
        help="sanitized reference to a completed candidate provenance review; omitted means ineligible",
    )
    parser.add_argument("--environment-fingerprint", required=True, help="Sanitized, non-personal environment identifier")
    parser.add_argument("--practical-threshold-percent", required=True, type=positive_float)
    parser.add_argument("--pairs", type=int, default=10, help="Measured paired repetitions (minimum 10)")
    parser.add_argument("--warmup-runs", type=int, default=2)
    parser.add_argument("--seed", type=positive_int, default=0x51A7E123)
    parser.add_argument("--slots", type=positive_int, default=8192)
    parser.add_argument("--operations", type=positive_int, default=50000)
    parser.add_argument("--timeout-seconds", type=positive_float, default=300.0)
    parser.add_argument(
        "--workloads",
        default=",".join(WORKLOADS),
        help="Comma-separated workload names: " + ", ".join(WORKLOADS),
    )
    args = parser.parse_args(argv)

    if args.pairs < 10:
        parser.error("--pairs must be at least 10 to establish a comparison")
    if args.warmup_runs < 1:
        parser.error("--warmup-runs must be at least 1")
    if args.slots < 256 or args.slots % 2 != 0:
        parser.error("--slots must be at least 256 and even for the controlled half-full Take experiment")
    if args.timeout_seconds <= 0:
        parser.error("--timeout-seconds must be positive")
    if not args.environment_fingerprint.strip():
        parser.error("--environment-fingerprint cannot be empty")
    for name in ("baseline_source_review", "candidate_source_review"):
        reference = getattr(args, name)
        if reference is not None and not reference.strip():
            parser.error(f"--{name.replace('_', '-')} cannot be empty")
    args.environment_fingerprint = args.environment_fingerprint.strip()
    if args.launcher_arg and not args.launcher:
        parser.error("--launcher-arg requires --launcher")
    args.launcher_command = tuple(([args.launcher] if args.launcher else []) + args.launcher_arg)
    workload_tokens = [item.strip() for item in args.workloads.split(",")]
    workloads = tuple(workload_tokens)
    if (
        not workloads
        or any(not item for item in workloads)
        or len(set(workloads)) != len(workloads)
        or any(item not in WORKLOADS for item in workloads)
    ):
        parser.error("--workloads contains an empty, duplicate, or unsupported workload")
    args.workloads = workloads

    if not args.benchmark.is_file():
        parser.error(f"benchmark executable does not exist: {args.benchmark}")
    return args


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    executable = args.benchmark.resolve()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    run_stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
    any_correctness_failure = False

    for workload in args.workloads:
        for candidate in CANDIDATES:
            for _ in range(args.warmup_runs):
                warmup = invoke(
                    executable, candidate, workload, args.seed, args.slots,
                    args.operations, args.timeout_seconds, args.launcher_command
                )
                if not warmup["correct"]:
                    raise RunnerError(
                        f"warm-up correctness failed for {candidate}/{workload}: "
                        f"{warmup['failed_cases']} failed cases"
                    )

        paired_results: list[tuple[str, dict[str, dict[str, Any]]]] = []
        for pair_index in range(args.pairs):
            order, suffix = pair_order(pair_index)
            pair_id = f"pair-{pair_index + 1:03d}-{suffix}"
            results_by_candidate: dict[str, dict[str, Any]] = {}
            for candidate in order:
                result = invoke(
                    executable, candidate, workload, args.seed, args.slots,
                    args.operations, args.timeout_seconds, args.launcher_command
                )
                results_by_candidate[candidate] = result
                if not result["correct"]:
                    any_correctness_failure = True
            paired_results.append((pair_id, results_by_candidate))

        workload_short = workload.replace("-", "_")
        experiment_id = f"descriptor-dirty-set-{workload_short}-operations_per_second-{run_stamp}"
        record = make_record(
            experiment_id=experiment_id,
            workload=workload,
            seed=args.seed,
            slots=args.slots,
            operations=args.operations,
            environment_fingerprint=args.environment_fingerprint,
            practical_threshold_percent=args.practical_threshold_percent,
            minimum_pairs=args.pairs,
            baseline_commit=args.baseline_commit,
            candidate_commit=args.candidate_commit,
            metric_name="operations_per_second",
            baseline_source_review=args.baseline_source_review,
            candidate_source_review=args.candidate_source_review,
            pairs=paired_results,
        )
        destination = output_dir / f"{experiment_id}.json"
        if destination.exists():
            raise RunnerError(f"refusing to overwrite an existing result record: {destination}")
        destination.write_text(json.dumps(record, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        print(destination)

    # The controlled drain is invoked independently; its preflight and timed run
    # cannot inherit a correctness result from any operation-stream workload.
    for candidate in CANDIDATES:
        for _ in range(args.warmup_runs):
            warmup = invoke(
                executable, candidate, CONTROLLED_DRAIN_WORKLOAD, args.seed,
                args.slots, args.operations, args.timeout_seconds, args.launcher_command
            )
            if not warmup["correct"]:
                raise RunnerError(
                    f"controlled drain warm-up failed for {candidate}: {warmup['failed_cases']} failed cases"
                )

    drain_pairs: list[tuple[str, dict[str, dict[str, Any]]]] = []
    for pair_index in range(args.pairs):
        order, suffix = pair_order(pair_index)
        pair_id = f"pair-{pair_index + 1:03d}-{suffix}"
        results_by_candidate: dict[str, dict[str, Any]] = {}
        for candidate in order:
            result = invoke(
                executable, candidate, CONTROLLED_DRAIN_WORKLOAD, args.seed,
                args.slots, args.operations, args.timeout_seconds, args.launcher_command
            )
            results_by_candidate[candidate] = result
            if not result["correct"]:
                any_correctness_failure = True
        drain_pairs.append((pair_id, results_by_candidate))
    drain_experiment_id = f"descriptor-dirty-set-controlled-half-full-take-latency-{run_stamp}"
    drain_record = make_record(
        experiment_id=drain_experiment_id,
        workload=CONTROLLED_DRAIN_WORKLOAD,
        seed=args.seed,
        slots=args.slots,
        operations=args.operations,
        environment_fingerprint=args.environment_fingerprint,
        practical_threshold_percent=args.practical_threshold_percent,
        minimum_pairs=args.pairs,
        baseline_commit=args.baseline_commit,
        candidate_commit=args.candidate_commit,
        metric_name="take_latency_ns",
        baseline_source_review=args.baseline_source_review,
        candidate_source_review=args.candidate_source_review,
        pairs=drain_pairs,
    )
    drain_destination = output_dir / f"{drain_experiment_id}.json"
    if drain_destination.exists():
        raise RunnerError(f"refusing to overwrite an existing result record: {drain_destination}")
    drain_destination.write_text(json.dumps(drain_record, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(drain_destination)

    return 1 if any_correctness_failure else 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except RunnerError as error:
        print(f"descriptor benchmark runner: {error}", file=sys.stderr)
        raise SystemExit(2)
