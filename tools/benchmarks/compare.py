#!/usr/bin/env python3
"""Compare paired benchmark runs without making incorrect candidates eligible."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import random
import re
import statistics
import sys
from pathlib import Path
from typing import Any


class InputError(ValueError):
    """The experiment record is malformed or internally inconsistent."""


def _object(value: Any, label: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        raise InputError(f"{label} must be an object")
    return value


def _array(value: Any, label: str) -> list[Any]:
    if not isinstance(value, list):
        raise InputError(f"{label} must be an array")
    return value


def _text(value: Any, label: str) -> str:
    if not isinstance(value, str) or not value.strip():
        raise InputError(f"{label} must be a non-empty string")
    return value


def _integer(value: Any, label: str, minimum: int = 0) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < minimum:
        raise InputError(f"{label} must be an integer >= {minimum}")
    return value


def _number(value: Any, label: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise InputError(f"{label} must be a number")
    result = float(value)
    if not math.isfinite(result):
        raise InputError(f"{label} must be finite")
    return result


def _finite_sha(value: Any, label: str) -> str:
    result = _text(value, label)
    if not re.fullmatch(r"[0-9a-f]{40}", result):
        raise InputError(f"{label} must be a 40-character lowercase commit SHA")
    return result


def _quantile(values: list[float], probability: float) -> float:
    ordered = sorted(values)
    if not ordered:
        raise InputError("cannot calculate a quantile from no values")
    position = (len(ordered) - 1) * probability
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    fraction = position - lower
    return ordered[lower] + (ordered[upper] - ordered[lower]) * fraction


def _summary(values: list[float]) -> dict[str, float]:
    if not values:
        raise InputError("cannot summarize an empty sample")
    q1 = _quantile(values, 0.25)
    q3 = _quantile(values, 0.75)
    return {
        "median": float(statistics.median(values)),
        "q1": q1,
        "q3": q3,
        "iqr": q3 - q1,
        "minimum": min(values),
        "maximum": max(values),
    }


def _correctness_passes(candidate: dict[str, Any]) -> bool:
    checks = candidate["correctness"]["checks"]
    return bool(checks) and all(
        check["passed"] is True and check["failed_cases"] == 0
        for check in checks
    )


def _accuracy_passes(
    candidate: dict[str, Any],
    metric_definitions: list[dict[str, Any]],
    pair_ids: list[str],
    runs_by_candidate: dict[str, dict[str, dict[str, Any]]],
) -> tuple[bool, dict[str, Any]]:
    results: dict[str, Any] = {}
    runs = runs_by_candidate[candidate["id"]]
    passed = True

    for definition in metric_definitions:
        name = definition["name"]
        direction = definition["direction"]
        gate = definition["acceptance"]
        values = [float(runs[pair_id]["metrics"][name]) for pair_id in pair_ids]
        summary = _summary(values)
        if direction == "lower_is_better":
            limit = float(gate["max"])
            within_limit = max(values) <= limit
            rule = "maximum"
        else:
            limit = float(gate["min"])
            within_limit = min(values) >= limit
            rule = "minimum"
        results[name] = {
            **summary,
            "unit": definition["unit"],
            "direction": direction,
            "acceptance_rule": rule,
            "acceptance_limit": limit,
            "within_limit": within_limit,
        }
        passed = passed and within_limit

    return passed, results


def _validate_experiment(data: Any) -> dict[str, Any]:
    root = _object(data, "experiment record")
    for key in ("schema_version", "experiment", "workload", "environment", "oracle", "candidates"):
        if key not in root:
            raise InputError(f"experiment record is missing {key!r}")
    if root["schema_version"] != 1:
        raise InputError("only schema_version 1 is supported")

    experiment = _object(root["experiment"], "experiment")
    for key in (
        "id", "subsystem", "hypothesis", "baseline_candidate_id",
        "minimum_paired_runs", "bootstrap_resamples", "primary_metric", "accuracy_metrics",
    ):
        if key not in experiment:
            raise InputError(f"experiment is missing {key!r}")
    for key in ("id", "subsystem", "hypothesis", "baseline_candidate_id"):
        _text(experiment[key], f"experiment.{key}")

    minimum_pairs = _integer(experiment["minimum_paired_runs"], "experiment.minimum_paired_runs", 3)
    bootstrap_resamples = _integer(experiment["bootstrap_resamples"], "experiment.bootstrap_resamples", 1000)
    if bootstrap_resamples > 100000:
        raise InputError("experiment.bootstrap_resamples must be <= 100000")

    primary = _object(experiment["primary_metric"], "experiment.primary_metric")
    for key in ("name", "unit", "direction", "minimum_improvement_percent"):
        if key not in primary:
            raise InputError(f"experiment.primary_metric is missing {key!r}")
    _text(primary["name"], "primary_metric.name")
    _text(primary["unit"], "primary_metric.unit")
    if primary["direction"] not in ("lower_is_better", "higher_is_better"):
        raise InputError("primary_metric.direction must be lower_is_better or higher_is_better")
    minimum_improvement = _number(primary["minimum_improvement_percent"], "primary_metric.minimum_improvement_percent")
    if minimum_improvement < 0 or minimum_improvement > 100:
        raise InputError("primary_metric.minimum_improvement_percent must be between 0 and 100")

    accuracy_definitions: list[dict[str, Any]] = []
    metric_names = {primary["name"]}
    for index, raw_definition in enumerate(_array(experiment["accuracy_metrics"], "experiment.accuracy_metrics")):
        definition = _object(raw_definition, f"accuracy_metrics[{index}]")
        for key in ("name", "unit", "direction", "acceptance"):
            if key not in definition:
                raise InputError(f"accuracy_metrics[{index}] is missing {key!r}")
        name = _text(definition["name"], f"accuracy_metrics[{index}].name")
        _text(definition["unit"], f"accuracy_metrics[{index}].unit")
        if name in metric_names:
            raise InputError(f"metric name {name!r} is duplicated")
        metric_names.add(name)
        if definition["direction"] not in ("lower_is_better", "higher_is_better"):
            raise InputError(f"accuracy metric {name!r} has an invalid direction")
        gate = _object(definition["acceptance"], f"accuracy metric {name!r}.acceptance")
        if definition["direction"] == "lower_is_better":
            if set(gate) != {"max"}:
                raise InputError(f"accuracy metric {name!r} requires acceptance.max")
            if _number(gate["max"], f"accuracy metric {name!r}.acceptance.max") < 0:
                raise InputError(f"accuracy metric {name!r}.acceptance.max cannot be negative")
        else:
            if set(gate) != {"min"}:
                raise InputError(f"accuracy metric {name!r} requires acceptance.min")
            _number(gate["min"], f"accuracy metric {name!r}.acceptance.min")
        accuracy_definitions.append(definition)

    _object(root["workload"], "workload")
    _object(root["environment"], "environment")
    _object(root["oracle"], "oracle")
    for label, fields in (
        ("workload", ("id", "input_id", "seed", "settings")),
        ("environment", ("platform", "backend", "cpu", "gpu", "os", "driver", "compiler")),
        ("oracle", ("id", "version", "description")),
    ):
        item = root[label]
        for key in fields:
            if key not in item:
                raise InputError(f"{label} is missing {key!r}")
        for key in fields:
            if key != "seed" and key != "settings":
                _text(item[key], f"{label}.{key}")
    if not isinstance(root["workload"]["settings"], dict):
        raise InputError("workload.settings must be an object")

    candidates = _array(root["candidates"], "candidates")
    if len(candidates) < 2:
        raise InputError("at least two candidates, including the baseline, are required")

    ids: set[str] = set()
    pair_sets: list[set[str]] = []
    runs_by_candidate: dict[str, dict[str, dict[str, Any]]] = {}
    candidate_by_id: dict[str, dict[str, Any]] = {}
    pair_orders: dict[str, set[int]] = {}
    required_metric_names = metric_names

    for candidate_index, raw_candidate in enumerate(candidates):
        candidate = _object(raw_candidate, f"candidates[{candidate_index}]")
        for key in ("id", "implementation_commit", "correctness", "runs"):
            if key not in candidate:
                raise InputError(f"candidates[{candidate_index}] is missing {key!r}")
        candidate_id = _text(candidate["id"], f"candidates[{candidate_index}].id")
        if candidate_id in ids:
            raise InputError(f"candidate id {candidate_id!r} is duplicated")
        ids.add(candidate_id)
        _finite_sha(candidate["implementation_commit"], f"candidate {candidate_id}.implementation_commit")

        correctness = _object(candidate["correctness"], f"candidate {candidate_id}.correctness")
        checks = _array(correctness.get("checks"), f"candidate {candidate_id}.correctness.checks")
        if not checks:
            raise InputError(f"candidate {candidate_id} must contain at least one correctness check")
        check_ids: set[str] = set()
        for check_index, raw_check in enumerate(checks):
            check = _object(raw_check, f"candidate {candidate_id}.correctness.checks[{check_index}]")
            for key in ("id", "passed", "cases", "failed_cases"):
                if key not in check:
                    raise InputError(f"candidate {candidate_id} correctness check is missing {key!r}")
            check_id = _text(check["id"], "correctness check id")
            if check_id in check_ids:
                raise InputError(f"candidate {candidate_id} has duplicate correctness check {check_id!r}")
            check_ids.add(check_id)
            if not isinstance(check["passed"], bool):
                raise InputError(f"candidate {candidate_id} check {check_id!r}.passed must be boolean")
            cases = _integer(check["cases"], f"candidate {candidate_id} check {check_id!r}.cases", 1)
            failed_cases = _integer(check["failed_cases"], f"candidate {candidate_id} check {check_id!r}.failed_cases")
            if failed_cases > cases:
                raise InputError(f"candidate {candidate_id} check {check_id!r} failed_cases exceeds cases")
            if check["passed"] != (failed_cases == 0):
                raise InputError(f"candidate {candidate_id} check {check_id!r} passed disagrees with failed_cases")

        candidate_runs: dict[str, dict[str, Any]] = {}
        orders_for_pairs: dict[str, int] = {}
        for run_index, raw_run in enumerate(_array(candidate["runs"], f"candidate {candidate_id}.runs")):
            run = _object(raw_run, f"candidate {candidate_id}.runs[{run_index}]")
            for key in ("pair_id", "order", "valid"):
                if key not in run:
                    raise InputError(f"candidate {candidate_id} run is missing {key!r}")
            pair_id = _text(run["pair_id"], f"candidate {candidate_id}.run.pair_id")
            if pair_id in candidate_runs:
                raise InputError(f"candidate {candidate_id} has duplicate pair_id {pair_id!r}")
            _integer(run["order"], f"candidate {candidate_id} run {pair_id}.order", 1)
            if not isinstance(run["valid"], bool):
                raise InputError(f"candidate {candidate_id} run {pair_id}.valid must be boolean")
            if run["valid"]:
                _integer(run.get("measurement_count"), f"candidate {candidate_id} run {pair_id}.measurement_count", 1)
                metrics = _object(run.get("metrics"), f"candidate {candidate_id} run {pair_id}.metrics")
                missing = required_metric_names - set(metrics)
                if missing:
                    raise InputError(f"candidate {candidate_id} run {pair_id} is missing metrics: {', '.join(sorted(missing))}")
                for name in required_metric_names:
                    value = _number(metrics[name], f"candidate {candidate_id} run {pair_id}.metrics.{name}")
                    if name == primary["name"] and value <= 0:
                        raise InputError(f"primary metric {name!r} must be > 0 for ratio-based paired comparison")
                run["metrics"] = metrics
            else:
                _text(run.get("exclusion_reason"), f"candidate {candidate_id} run {pair_id}.exclusion_reason")
            candidate_runs[pair_id] = run
            orders_for_pairs[pair_id] = run["order"]

        if not candidate_runs:
            raise InputError(f"candidate {candidate_id} has no run records")
        runs_by_candidate[candidate_id] = candidate_runs
        candidate_by_id[candidate_id] = candidate
        pair_sets.append(set(candidate_runs))

        for pair_id, order in orders_for_pairs.items():
            used = pair_orders.setdefault(pair_id, set())
            if order in used:
                raise InputError(f"paired block {pair_id!r} has duplicate execution order {order}")
            used.add(order)

    baseline_id = experiment["baseline_candidate_id"]
    if baseline_id not in ids:
        raise InputError("baseline_candidate_id does not match a candidate")
    if any(pair_set != pair_sets[0] for pair_set in pair_sets[1:]):
        raise InputError("all candidates must record the same pair_id set; mark a block invalid for every candidate if it must be excluded")

    return {
        "root": root,
        "experiment": experiment,
        "primary": primary,
        "accuracy_definitions": accuracy_definitions,
        "candidates": candidates,
        "candidate_by_id": candidate_by_id,
        "runs_by_candidate": runs_by_candidate,
        "pair_ids": sorted(pair_sets[0]),
        "minimum_pairs": minimum_pairs,
        "bootstrap_resamples": bootstrap_resamples,
        "baseline_id": baseline_id,
    }


def _paired_speedup(
    baseline_values: list[float],
    candidate_values: list[float],
    direction: str,
    bootstrap_resamples: int,
    random_seed: int,
) -> dict[str, Any]:
    if len(baseline_values) != len(candidate_values) or not baseline_values:
        raise InputError("paired speedup requires equal non-empty samples")

    ratios = []
    for baseline, candidate in zip(baseline_values, candidate_values, strict=True):
        if direction == "lower_is_better":
            ratios.append(baseline / candidate)
        else:
            ratios.append(candidate / baseline)

    point = float(statistics.median(ratios))
    rng = random.Random(random_seed)
    bootstrapped = []
    sample_count = len(ratios)
    for _ in range(bootstrap_resamples):
        resample = [ratios[rng.randrange(sample_count)] for _ in range(sample_count)]
        bootstrapped.append(float(statistics.median(resample)))

    return {
        "median_speedup": point,
        "median_improvement_percent": (point - 1.0) * 100.0,
        "paired_speedup_iqr": _quantile(ratios, 0.75) - _quantile(ratios, 0.25),
        "confidence_level": 0.95,
        "confidence_interval": {
            "lower": _quantile(bootstrapped, 0.025),
            "upper": _quantile(bootstrapped, 0.975),
            "method": "paired_percentile_bootstrap_of_median_speedup",
            "resamples": bootstrap_resamples,
            "paired_blocks": sample_count,
        },
        "paired_speedups": ratios,
    }


def _preferred_value(value: float, direction: str) -> float:
    return value if direction == "lower_is_better" else -value


def _dominates(left: dict[str, float], right: dict[str, float]) -> bool:
    keys = set(left)
    if keys != set(right):
        return False
    no_worse = all(left[key] <= right[key] for key in keys)
    strictly_better = any(left[key] < right[key] for key in keys)
    return no_worse and strictly_better


def compare_experiment(data: Any) -> dict[str, Any]:
    model = _validate_experiment(data)
    experiment = model["experiment"]
    primary = model["primary"]
    accuracy_definitions = model["accuracy_definitions"]
    baseline_id = model["baseline_id"]
    candidate_by_id = model["candidate_by_id"]
    runs_by_candidate = model["runs_by_candidate"]
    pair_ids = model["pair_ids"]

    common_pair_ids = [
        pair_id for pair_id in pair_ids
        if all(runs_by_candidate[candidate_id][pair_id]["valid"] for candidate_id in runs_by_candidate)
    ]
    excluded_pair_ids = [pair_id for pair_id in pair_ids if pair_id not in set(common_pair_ids)]
    minimum_pairs = model["minimum_pairs"]

    if len(common_pair_ids) < minimum_pairs:
        return {
            "schema_version": 1,
            "experiment_id": experiment["id"],
            "status": "insufficient_paired_runs",
            "baseline_candidate_id": baseline_id,
            "paired_blocks_used": len(common_pair_ids),
            "minimum_paired_runs": minimum_pairs,
            "excluded_pair_ids": excluded_pair_ids,
            "selection": {
                "decision": "no_winner",
                "candidate_id": None,
                "reason": "The number of fully valid paired blocks is below the predeclared minimum."
            },
            "candidates": [],
            "pareto_front": [],
        }

    primary_name = primary["name"]
    primary_direction = primary["direction"]
    baseline_candidate = candidate_by_id[baseline_id]
    baseline_correct = _correctness_passes(baseline_candidate)
    baseline_accuracy_pass, baseline_accuracy = _accuracy_passes(
        baseline_candidate, accuracy_definitions, common_pair_ids, runs_by_candidate
    )
    if not baseline_correct or not baseline_accuracy_pass:
        return {
            "schema_version": 1,
            "experiment_id": experiment["id"],
            "status": "baseline_not_qualified",
            "baseline_candidate_id": baseline_id,
            "paired_blocks_used": len(common_pair_ids),
            "minimum_paired_runs": minimum_pairs,
            "excluded_pair_ids": excluded_pair_ids,
            "selection": {
                "decision": "no_winner",
                "candidate_id": None,
                "reason": "The baseline fails its correctness checks or a predeclared accuracy limit."
            },
            "candidates": [{
                "id": baseline_id,
                "correctness_pass": baseline_correct,
                "accuracy_within_limits": baseline_accuracy_pass,
                "accuracy_metrics": baseline_accuracy,
                "eligible": False,
            }],
            "pareto_front": [],
        }

    baseline_runs = runs_by_candidate[baseline_id]
    baseline_primary_values = [float(baseline_runs[pair_id]["metrics"][primary_name]) for pair_id in common_pair_ids]
    baseline_primary_summary = _summary(baseline_primary_values)

    candidate_results: list[dict[str, Any]] = []
    candidate_vectors: dict[str, dict[str, float]] = {}
    candidate_performance_status: dict[str, str] = {}
    metric_directions = {primary_name: primary_direction}
    for definition in accuracy_definitions:
        metric_directions[definition["name"]] = definition["direction"]

    for candidate_id, candidate in candidate_by_id.items():
        runs = runs_by_candidate[candidate_id]
        primary_values = [float(runs[pair_id]["metrics"][primary_name]) for pair_id in common_pair_ids]
        primary_summary = _summary(primary_values)
        correctness_pass = _correctness_passes(candidate)
        accuracy_pass, accuracy_results = _accuracy_passes(
            candidate, accuracy_definitions, common_pair_ids, runs_by_candidate
        )
        eligible = correctness_pass and accuracy_pass
        result: dict[str, Any] = {
            "id": candidate_id,
            "implementation_commit": candidate["implementation_commit"],
            "correctness_pass": correctness_pass,
            "accuracy_within_limits": accuracy_pass,
            "primary_metric": {
                "name": primary_name,
                "unit": primary["unit"],
                **primary_summary,
            },
            "accuracy_metrics": accuracy_results,
            "eligible": eligible,
            "pareto_optimal": False,
        }

        if candidate_id == baseline_id:
            result["role"] = "baseline"
            result["paired_performance_vs_baseline"] = None
            candidate_performance_status[candidate_id] = "baseline"
        else:
            candidate_primary_values = [float(runs[pair_id]["metrics"][primary_name]) for pair_id in common_pair_ids]
            seed_material = f"{experiment['id']}\0{candidate_id}".encode("utf-8")
            random_seed = int.from_bytes(hashlib.sha256(seed_material).digest()[:8], "big")
            paired = _paired_speedup(
                baseline_primary_values,
                candidate_primary_values,
                primary_direction,
                model["bootstrap_resamples"],
                random_seed,
            )
            threshold = 1.0 + float(primary["minimum_improvement_percent"]) / 100.0
            lower = paired["confidence_interval"]["lower"]
            upper = paired["confidence_interval"]["upper"]
            if lower > threshold:
                performance_status = "improvement_demonstrated"
            elif upper < 1.0:
                performance_status = "regression_demonstrated"
            else:
                performance_status = "inconclusive"
            candidate_performance_status[candidate_id] = performance_status
            paired.pop("paired_speedups")
            paired["minimum_improvement_percent"] = primary["minimum_improvement_percent"]
            paired["status"] = performance_status
            paired["paired_blocks"] = len(common_pair_ids)
            result["role"] = "candidate"
            result["paired_performance_vs_baseline"] = paired

        if eligible:
            vector = {
                "primary": _preferred_value(primary_summary["median"], primary_direction)
            }
            for definition in accuracy_definitions:
                vector[f"accuracy:{definition['name']}"] = _preferred_value(
                    accuracy_results[definition["name"]]["median"],
                    definition["direction"],
                )
            candidate_vectors[candidate_id] = vector

        candidate_results.append(result)

    pareto_front = []
    eligible_ids = list(candidate_vectors)
    for candidate_id in eligible_ids:
        if not any(
            other_id != candidate_id and _dominates(candidate_vectors[other_id], candidate_vectors[candidate_id])
            for other_id in eligible_ids
        ):
            pareto_front.append(candidate_id)

    for result in candidate_results:
        result["pareto_optimal"] = result["id"] in pareto_front

    candidate_front = [candidate_id for candidate_id in pareto_front if candidate_id != baseline_id]
    if len(pareto_front) == 1 and candidate_front:
        only_candidate = candidate_front[0]
        if candidate_performance_status.get(only_candidate) == "improvement_demonstrated":
            selection = {
                "decision": "candidate_selected",
                "candidate_id": only_candidate,
                "reason": "The candidate is the sole Pareto-optimal eligible approach and its paired 95% bootstrap interval clears the predeclared practical-improvement threshold versus baseline.",
            }
        else:
            selection = {
                "decision": "no_demonstrated_performance_winner",
                "candidate_id": None,
                "reason": "The sole Pareto-optimal candidate has not demonstrated the predeclared performance improvement versus baseline.",
            }
    elif len(pareto_front) == 1 and pareto_front[0] == baseline_id:
        selection = {
            "decision": "retain_baseline",
            "candidate_id": baseline_id,
            "reason": "The baseline is the sole Pareto-optimal eligible approach.",
        }
    elif not candidate_front:
        selection = {
            "decision": "no_candidate_passed_gates",
            "candidate_id": None,
            "reason": "No candidate passed all correctness and accuracy gates.",
        }
    else:
        selection = {
            "decision": "tradeoff_no_unique_winner",
            "candidate_id": None,
            "reason": "Multiple eligible approaches remain Pareto-optimal; choose by an explicitly agreed workload or platform priority rather than an invented weighted score.",
        }

    return {
        "schema_version": 1,
        "experiment_id": experiment["id"],
        "status": "compared",
        "baseline_candidate_id": baseline_id,
        "primary_metric": {
            "name": primary_name,
            "unit": primary["unit"],
            "direction": primary_direction,
        },
        "paired_blocks_used": len(common_pair_ids),
        "minimum_paired_runs": minimum_pairs,
        "bootstrap_resamples": model["bootstrap_resamples"],
        "excluded_pair_ids": excluded_pair_ids,
        "selection": selection,
        "pareto_front": pareto_front,
        "candidates": candidate_results,
    }


def _format_table(report: dict[str, Any]) -> str:
    lines = [
        f"Experiment: {report['experiment_id']}",
        f"Status: {report['status']}",
    ]
    if report["status"] != "compared":
        lines.append(f"Decision: {report['selection']['decision']} — {report['selection']['reason']}")
        return "\n".join(lines)

    primary = report["primary_metric"]
    lines.append(
        f"Paired blocks: {report['paired_blocks_used']} "
        f"(minimum {report['minimum_paired_runs']}); excluded: {len(report['excluded_pair_ids'])}"
    )
    lines.append(
        f"{'Candidate':<20} {'Correct':<8} {'Accuracy':<9} "
        f"{'Median ' + primary['name']:<18} {'Speedup [95% CI]':<27} {'Pareto':<7}"
    )
    lines.append("-" * 100)

    for candidate in report["candidates"]:
        paired = candidate["paired_performance_vs_baseline"]
        if paired is None:
            speed = "baseline"
        else:
            ci = paired["confidence_interval"]
            speed = (
                f"{paired['median_speedup']:.4f} "
                f"[{ci['lower']:.4f}, {ci['upper']:.4f}] "
                f"{paired['status']}"
            )
        metric = candidate["primary_metric"]
        lines.append(
            f"{candidate['id']:<20} "
            f"{('PASS' if candidate['correctness_pass'] else 'FAIL'):<8} "
            f"{('PASS' if candidate['accuracy_within_limits'] else 'FAIL'):<9} "
            f"{metric['median']:.6g} {primary['unit']:<10} "
            f"{speed:<27} "
            f"{('yes' if candidate['pareto_optimal'] else ''):<7}"
        )

    decision = report["selection"]
    lines.append("")
    lines.append(f"Decision: {decision['decision']}")
    if decision["candidate_id"]:
        lines.append(f"Selected: {decision['candidate_id']}")
    lines.append(decision["reason"])
    if report["pareto_front"]:
        lines.append(f"Pareto front: {', '.join(report['pareto_front'])}")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Compare paired candidate runs after correctness and accuracy gating."
    )
    parser.add_argument("experiment", type=Path, help="local version-1 experiment JSON record")
    parser.add_argument("--json", action="store_true", help="write the complete comparison report to stdout")
    parser.add_argument("--json-out", type=Path, help="also write the comparison report to this local file")
    args = parser.parse_args(argv)

    try:
        raw = json.loads(args.experiment.read_text(encoding="utf-8"))
        report = compare_experiment(raw)
        serialized = json.dumps(report, indent=2, sort_keys=True, allow_nan=False) + "\n"
        if args.json_out:
            args.json_out.write_text(serialized, encoding="utf-8")
        if args.json:
            sys.stdout.write(serialized)
        else:
            sys.stdout.write(_format_table(report) + "\n")
        if report["status"] != "compared":
            return 3
        return 0
    except (OSError, json.JSONDecodeError, InputError, KeyError, TypeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
