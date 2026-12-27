from __future__ import annotations

import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from compare_experiments import InputError, compare


BASE_SHA = "1" * 40
CANDIDATE_SHA = "2" * 40


def make_record(candidate_value: float = 8.0, *, candidate_status: str = "pass",
                pairs: int = 10) -> dict:
    runs = []
    for index in range(pairs):
        pair_id = f"pair-{index:02d}"
        correctness = {
            "status": "pass",
            "required_tests": 10,
            "passed_tests": 10,
            "failed_tests": 0,
            "oracle_id": "synthetic-oracle-v1",
        }
        runs.append({
            "pair_id": pair_id,
            "candidate_id": "baseline",
            "valid": True,
            "correctness": copy.deepcopy(correctness),
            "measurements": {"primary": 10.0},
            "measured_samples": 100,
        })
        candidate_correctness = copy.deepcopy(correctness)
        if candidate_status != "pass":
            candidate_correctness.update({
                "status": candidate_status,
                "passed_tests": 9,
                "failed_tests": 1,
            })
        runs.append({
            "pair_id": pair_id,
            "candidate_id": "candidate-a",
            "valid": True,
            "correctness": candidate_correctness,
            "measurements": {"primary": candidate_value},
            "measured_samples": 100,
        })
    return {
        "schema_version": "1.0.0",
        "experiment": {
            "id": "synthetic-comparison-001",
            "subsystem": "synthetic-math",
            "workload_id": "sha256:" + "a" * 64,
            "environment_fingerprint": "ci-windows-x64-python312",
            "primary_metric": {
                "name": "operation_latency",
                "unit": "ms",
                "direction": "lower_is_better",
            },
            "baseline_candidate_id": "baseline",
            "practical_threshold_percent": 2.0,
            "minimum_pairs": 10,
        },
        "candidates": [
            {
                "id": "baseline",
                "implementation_commit": BASE_SHA,
                "source_admissible": True,
                "source_provenance": {
                    "repository": "HelaFaye/SixEra",
                    "commit": BASE_SHA,
                    "port_record": "docs/PORTING-DECISIONS.md#baseline",
                },
            },
            {
                "id": "candidate-a",
                "implementation_commit": CANDIDATE_SHA,
                "source_admissible": True,
                "source_provenance": {
                    "repository": "HelaFaye/SixEra",
                    "commit": CANDIDATE_SHA,
                    "port_record": "PR#27-synthetic-candidate-review",
                },
            },
        ],
        "runs": runs,
    }


class CompareExperimentsTests(unittest.TestCase):
    def test_correct_candidate_with_repeatable_gain_is_selected(self) -> None:
        result = compare(make_record())
        self.assertEqual(result["decision"], "candidate_faster:candidate-a")
        candidate = result["candidates"][0]
        self.assertEqual(candidate["correctness_gate"], "pass")
        self.assertAlmostEqual(candidate["median_speedup"], 1.25)
        self.assertEqual(candidate["performance_decision"], "faster")

    def test_fast_but_incorrect_candidate_is_never_eligible(self) -> None:
        result = compare(make_record(candidate_value=0.01, candidate_status="fail"))
        candidate = result["candidates"][0]
        self.assertEqual(result["decision"], "no_eligible_candidate")
        self.assertEqual(candidate["correctness_gate"], "fail")
        self.assertFalse(candidate["eligible_for_performance_selection"])
        self.assertNotIn("median_speedup", candidate)

    def test_too_few_pairs_cannot_establish_a_winner(self) -> None:
        result = compare(make_record(pairs=3))
        self.assertEqual(result["decision"], "no_eligible_candidate")
        self.assertEqual(result["candidates"][0]["paired_runs"], 3)

    def test_invalid_run_requires_a_reason_and_is_not_paired(self) -> None:
        record = make_record()
        run = next(item for item in record["runs"] if item["candidate_id"] == "candidate-a")
        run["valid"] = False
        with self.assertRaises(InputError):
            compare(record)
        run["invalidation_reason"] = "synthetic injected background load"
        result = compare(record)
        self.assertEqual(result["candidates"][0]["paired_runs"], 9)
        self.assertEqual(result["candidates"][0]["invalidated_pairs"], ["pair-00"])

    def test_admissible_candidate_requires_source_provenance(self) -> None:
        record = make_record()
        del record["candidates"][1]["source_provenance"]
        with self.assertRaisesRegex(InputError, "source_admissible requires source_provenance"):
            compare(record)

    def test_source_provenance_commit_must_match_implementation_commit(self) -> None:
        record = make_record()
        record["candidates"][1]["source_provenance"]["commit"] = "3" * 40
        with self.assertRaisesRegex(InputError, "must match implementation_commit"):
            compare(record)

    def test_source_provenance_requires_nonempty_reference(self) -> None:
        record = make_record()
        record["candidates"][1]["source_provenance"]["port_record"] = " "
        with self.assertRaisesRegex(InputError, "source_provenance.port_record is required"):
            compare(record)

    def test_unadmissible_candidate_can_omit_source_provenance(self) -> None:
        record = make_record()
        record["candidates"][1]["source_admissible"] = False
        del record["candidates"][1]["source_provenance"]
        result = compare(record)
        self.assertEqual(result["decision"], "no_eligible_candidate")
        self.assertFalse(result["candidates"][0]["source_admissible"])

    def test_unadmissible_source_blocks_performance_selection(self) -> None:
        record = make_record()
        record["candidates"][1]["source_admissible"] = False
        result = compare(record)
        self.assertEqual(result["decision"], "no_eligible_candidate")
        self.assertFalse(result["candidates"][0]["source_admissible"])

    def test_unknown_candidate_and_duplicate_pair_are_rejected(self) -> None:
        record = make_record()
        record["runs"][0]["candidate_id"] = "unknown"
        with self.assertRaises(InputError):
            compare(record)
        record = make_record()
        record["runs"].append(copy.deepcopy(record["runs"][0]))
        with self.assertRaises(InputError):
            compare(record)

    def test_baseline_correctness_failure_invalidates_experiment(self) -> None:
        record = make_record()
        record["runs"][0]["correctness"]["status"] = "fail"
        record["runs"][0]["correctness"]["failed_tests"] = 1
        record["runs"][0]["correctness"]["passed_tests"] = 9
        result = compare(record)
        self.assertEqual(result["decision"], "invalid_baseline")


if __name__ == "__main__":
    unittest.main()
