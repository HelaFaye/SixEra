#!/usr/bin/env python3
"""Compare paired experiment runs without allowing performance to override correctness."""

from __future__ import annotations

import argparse
import json
import math
import random
import re
import statistics
import sys
from pathlib import Path
from typing import Any

SCHEMA_VERSION = "1.0.0"
BOOTSTRAP_RESAMPLES = 5000
SHA_PATTERN = re.compile(r"^(?:[0-9a-f]{40}|[0-9a-f]{64})$")


class InputError(ValueError):
    """Raised when an experiment record is incomplete or internally inconsistent."""


def _require(condition: bool, message: str) -> None:
    if not condition:
        raise InputError(message)


def _number(value: Any, label: str, *, positive: bool = False) -> float:
    _require(isinstance(value, (int, float)) and not isinstance(value, bool), f"{label} must be numeric")
    result = float(value)
    _require(math.isfinite(result), f"{label} must be finite")
    _require(not positive or result > 0.0, f"{label} must be greater than zero")
    return result


def validate_record(record: Any) -> dict[str, Any]:
    _require(isinstance(record, dict), "top-level JSON value must be an object")
    _require(record.get("schema_version") == SCHEMA_VERSION, f"schema_version must be {SCHEMA_VERSION}")

    experiment = record.get("experiment")
    _require(isinstance(experiment, dict), "experiment must be an object")
    for field in ("id", "subsystem", "workload_id", "environment_fingerprint"):
        _require(isinstance(experiment.get(field), str) and experiment[field].strip(), f"experiment.{field} is required")

    metric = experiment.get("primary_metric")
    _require(isinstance(metric, dict), "experiment.primary_metric must be an object")
    _require(isinstance(metric.get("name"), str) and metric["name"].strip(), "primary metric name is required")
    _require(isinstance(metric.get("unit"), str) and metric["unit"].strip(), "primary metric unit is required")
    _require(metric.get("direction") in ("lower_is_better", "higher_is_better"), "primary metric direction is invalid")
    threshold = _number(experiment.get("practical_threshold_percent"), "practical_threshold_percent")
    _require(threshold >= 0.0, "practical_threshold_percent cannot be negative")
    minimum_pairs = experiment.get("minimum_pairs", 10)
    _require(isinstance(minimum_pairs, int) and not isinstance(minimum_pairs, bool) and minimum_pairs >= 2,
             "minimum_pairs must be an integer >= 2")
    baseline_id = experiment.get("baseline_candidate_id")
    _require(isinstance(baseline_id, str) and baseline_id, "baseline_candidate_id is required")

    candidates = record.get("candidates")
    _require(isinstance(candidates, list) and len(candidates) >= 2, "at least a baseline and one candidate are required")
    candidate_map: dict[str, dict[str, Any]] = {}
    for candidate in candidates:
        _require(isinstance(candidate, dict), "each candidate must be an object")
        candidate_id = candidate.get("id")
        _require(isinstance(candidate_id, str) and candidate_id, "candidate id is required")
        _require(candidate_id not in candidate_map, f"duplicate candidate id: {candidate_id}")
        commit = candidate.get("implementation_commit")
        _require(isinstance(commit, str) and SHA_PATTERN.fullmatch(commit) is not None,
                 f"{candidate_id}: implementation_commit must be a full 40- or 64-character SHA")
        _require(isinstance(candidate.get("source_admissible"), bool),
                 f"{candidate_id}: source_admissible must be explicitly true or false")
        provenance = candidate.get("source_provenance")
        if candidate["source_admissible"]:
            _require(isinstance(provenance, dict),
                     f"{candidate_id}: source_admissible requires source_provenance")
        if provenance is not None:
            _require(isinstance(provenance, dict),
                     f"{candidate_id}: source_provenance must be an object")
            for field in ("repository", "port_record"):
                _require(isinstance(provenance.get(field), str) and provenance[field].strip(),
                         f"{candidate_id}: source_provenance.{field} is required")
            provenance_commit = provenance.get("commit")
            _require(isinstance(provenance_commit, str) and SHA_PATTERN.fullmatch(provenance_commit) is not None,
                     f"{candidate_id}: source_provenance.commit must be a full 40- or 64-character SHA")
            _require(provenance_commit == commit,
                     f"{candidate_id}: source_provenance.commit must match implementation_commit")
            for field in ("path", "license"):
                if field in provenance:
                    _require(isinstance(provenance[field], str) and provenance[field].strip(),
                             f"{candidate_id}: source_provenance.{field} cannot be empty")
        candidate_map[candidate_id] = candidate
    _require(baseline_id in candidate_map, "baseline_candidate_id does not name a candidate")

    runs = record.get("runs")
    _require(isinstance(runs, list) and runs, "runs must be a non-empty array")
    seen: set[tuple[str, str]] = set()
    for run in runs:
        _require(isinstance(run, dict), "each run must be an object")
        pair_id, candidate_id = run.get("pair_id"), run.get("candidate_id")
        _require(isinstance(pair_id, str) and pair_id, "run.pair_id is required")
        _require(candidate_id in candidate_map, f"run references unknown candidate: {candidate_id}")
        key = (pair_id, candidate_id)
        _require(key not in seen, f"duplicate run for pair/candidate: {key}")
        seen.add(key)
        valid = run.get("valid")
        _require(isinstance(valid, bool), "run.valid must be boolean")
        if not valid:
            _require(isinstance(run.get("invalidation_reason"), str) and run["invalidation_reason"].strip(),
                     f"invalid run {key} requires invalidation_reason")
        correctness = run.get("correctness")
        _require(isinstance(correctness, dict), f"run {key} requires correctness")
        _require(correctness.get("status") in ("pass", "fail", "not_run"),
                 f"run {key} correctness.status must be pass, fail, or not_run")
        for field in ("required_tests", "passed_tests", "failed_tests"):
            value = correctness.get(field)
            _require(isinstance(value, int) and not isinstance(value, bool) and value >= 0,
                     f"run {key} correctness.{field} must be a non-negative integer")
        _require(correctness["passed_tests"] + correctness["failed_tests"] == correctness["required_tests"],
                 f"run {key} correctness counts must account for every required test")
        if correctness["status"] == "pass":
            _require(correctness["passed_tests"] == correctness["required_tests"] and correctness["failed_tests"] == 0,
                     f"run {key} cannot pass with incomplete or failed correctness tests")
        elif correctness["status"] == "fail":
            _require(correctness["failed_tests"] > 0, f"run {key} fail status requires at least one failed test")
        else:
            _require(correctness["required_tests"] == 0, f"run {key} not_run status cannot claim required tests")
        _require(isinstance(correctness.get("oracle_id"), str) and correctness["oracle_id"].strip(),
                 f"run {key} requires oracle_id")
        measurements = run.get("measurements")
        _require(isinstance(measurements, dict), f"run {key} requires measurements")
        _number(measurements.get("primary"), f"run {key} primary measurement", positive=True)
        _require(isinstance(run.get("measured_samples"), int) and run["measured_samples"] > 0,
                 f"run {key} measured_samples must be a positive integer")
    return record


def _percentile(values: list[float], fraction: float) -> float:
    ordered = sorted(values)
    position = (len(ordered) - 1) * fraction
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (position - lower)


def _bootstrap_median_interval(values: list[float], seed_text: str) -> list[float]:
    rng = random.Random(seed_text)
    medians = [
        statistics.median(rng.choices(values, k=len(values)))
        for _ in range(BOOTSTRAP_RESAMPLES)
    ]
    return [_percentile(medians, 0.025), _percentile(medians, 0.975)]


def compare(record: dict[str, Any]) -> dict[str, Any]:
    record = validate_record(record)
    experiment = record["experiment"]
    metric = experiment["primary_metric"]
    baseline_id = experiment["baseline_candidate_id"]
    candidate_map = {candidate["id"]: candidate for candidate in record["candidates"]}
    runs_by_candidate: dict[str, dict[str, dict[str, Any]]] = {key: {} for key in candidate_map}
    for run in record["runs"]:
        runs_by_candidate[run["candidate_id"]][run["pair_id"]] = run

    baseline_runs = runs_by_candidate[baseline_id]
    baseline_failures = [
        pair_id for pair_id, run in baseline_runs.items()
        if run["correctness"]["status"] != "pass" or run["correctness"]["failed_tests"] > 0
    ]
    baseline_admissible = candidate_map[baseline_id]["source_admissible"]
    results: list[dict[str, Any]] = []
    eligible_speedups: list[tuple[str, float]] = []

    for candidate_id, candidate in candidate_map.items():
        if candidate_id == baseline_id:
            continue
        candidate_runs = runs_by_candidate[candidate_id]
        correctness_failures = [
            pair_id for pair_id, run in candidate_runs.items()
            if run["correctness"]["status"] != "pass" or run["correctness"]["failed_tests"] > 0
        ]
        not_run = [
            pair_id for pair_id, run in candidate_runs.items()
            if run["correctness"]["status"] == "not_run"
        ]
        admissible = candidate["source_admissible"] and baseline_admissible
        shared_ids = sorted(set(baseline_runs) & set(candidate_runs))
        valid_pairs: list[tuple[str, float]] = []
        invalid_pairs: list[str] = []
        for pair_id in shared_ids:
            base_run, candidate_run = baseline_runs[pair_id], candidate_runs[pair_id]
            if not base_run["valid"] or not candidate_run["valid"]:
                invalid_pairs.append(pair_id)
                continue
            base_value = float(base_run["measurements"]["primary"])
            candidate_value = float(candidate_run["measurements"]["primary"])
            ratio = (base_value / candidate_value if metric["direction"] == "lower_is_better"
                     else candidate_value / base_value)
            valid_pairs.append((pair_id, ratio))

        speedups = [ratio for _, ratio in valid_pairs]
        enough_pairs = len(speedups) >= experiment.get("minimum_pairs", 10)
        correctness_pass = not baseline_failures and not correctness_failures and not not_run
        eligible = admissible and correctness_pass and enough_pairs
        summary: dict[str, Any] = {
            "candidate_id": candidate_id,
            "source_admissible": admissible,
            "correctness_gate": "pass" if correctness_pass else "fail",
            "correctness_failure_pairs": correctness_failures,
            "correctness_not_run_pairs": not_run,
            "paired_runs": len(speedups),
            "invalidated_pairs": invalid_pairs,
            "missing_pairs": sorted(set(baseline_runs) ^ set(candidate_runs)),
            "eligible_for_performance_selection": eligible,
            "primary_metric": metric["name"],
            "unit": metric["unit"],
        }
        if eligible:
            median_speedup = statistics.median(speedups)
            ci = _bootstrap_median_interval(speedups, f'{experiment["id"]}:{candidate_id}')
            practical_ratio = 1.0 + float(experiment["practical_threshold_percent"]) / 100.0
            if ci[0] > practical_ratio:
                decision = "faster"
            elif ci[1] < 1.0 / practical_ratio:
                decision = "slower"
            else:
                decision = "no_demonstrated_win"
            summary.update({
                "median_speedup": median_speedup,
                "speedup_iqr": _percentile(speedups, 0.75) - _percentile(speedups, 0.25),
                "speedup_95_percent_bootstrap_ci": ci,
                "practical_threshold_percent": experiment["practical_threshold_percent"],
                "performance_decision": decision,
            })
            if decision == "faster":
                eligible_speedups.append((candidate_id, median_speedup))
        else:
            summary["performance_decision"] = "not_ranked"
        results.append(summary)

    if not baseline_admissible or baseline_failures:
        overall = "invalid_baseline"
    elif eligible_speedups:
        best_id, _ = max(eligible_speedups, key=lambda item: item[1])
        overall = "candidate_faster:" + best_id
    elif any(item["eligible_for_performance_selection"] for item in results):
        overall = "no_demonstrated_winner"
    else:
        overall = "no_eligible_candidate"
    return {
        "schema_version": SCHEMA_VERSION,
        "experiment_id": experiment["id"],
        "baseline_candidate_id": baseline_id,
        "primary_metric": metric,
        "minimum_pairs": experiment.get("minimum_pairs", 10),
        "decision": overall,
        "candidates": results,
        "interpretation": (
            "Correctness and source admissibility are hard gates. Speedup is the paired median "
            "ratio; the interval is a deterministic percentile bootstrap over paired ratios. "
            "No title/device qualification is implied by this offline analysis."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="experiment JSON record")
    parser.add_argument("-o", "--output", type=Path, help="write comparison JSON to this path")
    args = parser.parse_args()
    try:
        record = json.loads(args.input.read_text(encoding="utf-8"))
        result = compare(record)
        rendered = json.dumps(result, indent=2, sort_keys=True) + "\n"
        if args.output:
            args.output.write_text(rendered, encoding="utf-8")
        else:
            sys.stdout.write(rendered)
    except (OSError, json.JSONDecodeError, InputError) as error:
        print(f"compare-experiments: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
