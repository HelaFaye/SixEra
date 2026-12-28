from __future__ import annotations

import io
import sys
import unittest
from contextlib import redirect_stderr
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "benchmarks"))
from run_descriptor_dirty_set import (  # noqa: E402
    BASELINE_COMMIT,
    CONTROLLED_DRAIN_WORKLOAD,
    METRICS,
    RunnerError,
    build_command,
    make_record,
    pair_order,
    parse_args,
    parse_benchmark_output,
    workload_identity,
)


class DescriptorDirtySetRunnerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.atomic = {
            "candidate": "atomic",
            "workload": "sparse",
            "correct": True,
            "failed_cases": 0,
            "operation_count": 1000,
            "elapsed_ns": 1000000,
            "operations_per_second": 1000000.0,
            "take_latency_ns": 0,
        }
        self.mutex = {
            **self.atomic,
            "candidate": "mutex",
            "operations_per_second": 750000.0,
            "take_latency_ns": 0,
        }

    def test_default_baseline_is_a_full_exact_commit_sha(self) -> None:
        self.assertEqual(BASELINE_COMMIT, "bc09bca77583ccc173b1b1d23dbddab2538ff29b")
        self.assertEqual(len(BASELINE_COMMIT), 40)

    def test_runner_requires_even_slots_for_controlled_drain(self) -> None:
        with redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit):
                parse_args([
                    "--benchmark", "bench.exe",
                    "--output-dir", "results",
                    "--candidate-commit", "b" * 40,
                    "--environment-fingerprint", "synthetic-test",
                    "--practical-threshold-percent", "2.0",
                    "--slots", "8193",
                ])

    def test_pair_order_is_counterbalanced_abba(self) -> None:
        self.assertEqual([pair_order(index)[1] for index in range(8)],
                         ["AB", "BA", "BA", "AB", "AB", "BA", "BA", "AB"])

    def test_workload_identity_is_stable_and_sensitive_to_inputs(self) -> None:
        first = workload_identity("sparse", 123, 8192, 50000)
        self.assertEqual(first, workload_identity("sparse", 123, 8192, 50000))
        self.assertNotEqual(first, workload_identity("dense", 123, 8192, 50000))
        self.assertEqual(
            workload_identity("multi-writer-drainer", 123, 8192, 10),
            workload_identity("multi-writer-drainer", 999, 8192, 90000),
        )
        self.assertEqual(
            workload_identity("controlled-half-full-take", 123, 8192, 10),
            workload_identity("controlled-half-full-take", 999, 8192, 90000),
        )

    def test_command_uses_exact_candidate_and_workload_inputs(self) -> None:
        command = build_command(Path("bench.exe"), "mutex", "dense", 7, 2048, 9000)
        self.assertEqual(command[1:], [
            "--candidate", "mutex", "--workload", "dense", "--seed", "7",
            "--slots", "2048", "--operations", "9000",
        ])

    def test_command_supports_fex_and_proton_launcher_prefixes(self) -> None:
        fex = build_command(
            Path("bench-linux-x64"), "atomic", "sparse", 7, 2048, 9000,
            launcher=("FEXInterpreter",),
        )
        self.assertEqual(fex[:2], ["FEXInterpreter", "bench-linux-x64"])
        proton = build_command(
            Path("bench-windows-x64.exe"), "mutex", "dense", 7, 2048, 9000,
            launcher=("proton", "run"),
        )
        self.assertEqual(proton[:3], ["proton", "run", "bench-windows-x64.exe"])

    def test_output_parser_rejects_correctness_disagreement(self) -> None:
        result = parse_benchmark_output('{"candidate":"atomic","workload":"sparse","correct":true,'
                                        '"failed_cases":0,"operation_count":10,"elapsed_ns":20,'
                                        '"operations_per_second":500.0,"take_latency_ns":0}')
        self.assertTrue(result["correct"])
        with self.assertRaises(RunnerError):
            parse_benchmark_output('{"candidate":"atomic","workload":"sparse","correct":true,'
                                   '"failed_cases":1,"operation_count":10,"elapsed_ns":20,'
                                   '"operations_per_second":500.0,"take_latency_ns":0}')

    def test_v1_records_separate_throughput_and_drain_latency(self) -> None:
        pairs = [
            ("pair-001-AB", {"atomic": self.atomic, "mutex": self.mutex}),
            ("pair-002-BA", {"atomic": self.atomic, "mutex": self.mutex}),
        ]
        common = {
            "experiment_id": "synthetic-experiment",
            "workload": "sparse",
            "seed": 123,
            "slots": 8192,
            "operations": 1000,
            "environment_fingerprint": "windows-x64-msvc-local",
            "practical_threshold_percent": 2.0,
            "minimum_pairs": 2,
            "baseline_commit": "a" * 40,
            "candidate_commit": "b" * 40,
            "pairs": pairs,
        }
        throughput = make_record(**common, metric_name="operations_per_second")
        drain_atomic = {
            **self.atomic,
            "workload": CONTROLLED_DRAIN_WORKLOAD,
            "operation_count": 1,
            "take_latency_ns": 2000,
        }
        drain_mutex = {
            **self.mutex,
            "workload": CONTROLLED_DRAIN_WORKLOAD,
            "operation_count": 1,
            "take_latency_ns": 3000,
        }
        drain_common = {
            **common,
            "workload": CONTROLLED_DRAIN_WORKLOAD,
            "pairs": [
                ("pair-001-AB", {"atomic": drain_atomic, "mutex": drain_mutex}),
                ("pair-002-BA", {"atomic": drain_atomic, "mutex": drain_mutex}),
            ],
        }
        drain = make_record(**drain_common, metric_name="take_latency_ns")
        self.assertEqual(throughput["schema_version"], "1.0.0")
        self.assertFalse(throughput["candidates"][0]["source_admissible"])
        self.assertFalse(throughput["candidates"][1]["source_admissible"])
        self.assertEqual(throughput["experiment"]["primary_metric"]["direction"], "higher_is_better")
        self.assertEqual(drain["experiment"]["primary_metric"]["direction"], "lower_is_better")
        self.assertEqual(throughput["runs"][0]["measurements"]["primary"], 1000000.0)
        self.assertEqual(drain["runs"][0]["measurements"]["primary"], 2000.0)
        self.assertEqual(throughput["runs"][0]["measured_samples"], 1000)
        self.assertEqual(drain["runs"][0]["measured_samples"], 1)
        self.assertEqual(drain["experiment"]["workload_id"].split(":")[2], CONTROLLED_DRAIN_WORKLOAD)
        self.assertEqual(len(throughput["runs"]), 4)
        self.assertEqual(throughput["runs"][0]["correctness"]["status"], "pass")
        self.assertEqual(set(METRICS), {"operations_per_second", "take_latency_ns"})

    def test_source_admissibility_requires_separate_review_references(self) -> None:
        pairs = [("pair-001-AB", {"atomic": self.atomic, "mutex": self.mutex})]
        record = make_record(
            experiment_id="synthetic-source-review",
            workload="sparse",
            seed=123,
            slots=8192,
            operations=1000,
            environment_fingerprint="windows-x64-msvc-local",
            practical_threshold_percent=2.0,
            minimum_pairs=2,
            baseline_commit="a" * 40,
            candidate_commit="b" * 40,
            metric_name="operations_per_second",
            baseline_source_review="docs/PORTING-DECISIONS.md#baseline",
            candidate_source_review="PR#29-candidate-provenance-review",
            pairs=pairs,
        )
        baseline, candidate = record["candidates"]
        self.assertTrue(baseline["source_admissible"])
        self.assertTrue(candidate["source_admissible"])
        self.assertEqual(baseline["source_provenance"]["commit"], "a" * 40)
        self.assertEqual(candidate["source_provenance"]["commit"], "b" * 40)
        self.assertEqual(
            candidate["source_provenance"]["port_record"],
            "PR#29-candidate-provenance-review",
        )

    def test_source_review_reference_cannot_be_blank(self) -> None:
        with self.assertRaises(RunnerError):
            make_record(
                experiment_id="synthetic-blank-source-review",
                workload="sparse",
                seed=123,
                slots=8192,
                operations=1000,
                environment_fingerprint="windows-x64-msvc-local",
                practical_threshold_percent=2.0,
                minimum_pairs=2,
                baseline_commit="a" * 40,
                candidate_commit="b" * 40,
                metric_name="operations_per_second",
                baseline_source_review=" ",
                pairs=[("pair-001-AB", {"atomic": self.atomic, "mutex": self.mutex})],
            )

    def test_failed_oracle_remains_a_failed_run_not_a_performance_win(self) -> None:
        bad = {**self.mutex, "correct": False, "failed_cases": 3}
        record = make_record(
            experiment_id="synthetic-failure",
            workload="sparse",
            seed=123,
            slots=8192,
            operations=1000,
            environment_fingerprint="windows-x64-msvc-local",
            practical_threshold_percent=2.0,
            minimum_pairs=2,
            baseline_commit="a" * 40,
            candidate_commit="b" * 40,
            metric_name="operations_per_second",
            pairs=[("pair-001-AB", {"atomic": self.atomic, "mutex": bad})],
        )
        candidate_run = next(run for run in record["runs"] if run["candidate_id"] == "mutex-bitmap")
        self.assertTrue(candidate_run["valid"])
        self.assertEqual(candidate_run["correctness"]["status"], "fail")
        self.assertEqual(candidate_run["correctness"]["failed_tests"], 1)
 
    def test_controlled_drain_command_is_a_distinct_workload(self) -> None:
        command = build_command(
            Path("bench.exe"), "atomic", CONTROLLED_DRAIN_WORKLOAD, 0x1234, 4096, 50000
        )
        self.assertIn(CONTROLLED_DRAIN_WORKLOAD, command)
        result = parse_benchmark_output(
            '{"candidate":"atomic","workload":"controlled-half-full-take","correct":true,'
            '"failed_cases":0,"operation_count":1,"elapsed_ns":20,'
            '"operations_per_second":50000.0,"take_latency_ns":20}'
        )
        self.assertTrue(result["correct"])

    def test_take_latency_record_rejects_operation_stream_workload(self) -> None:
        with self.assertRaises(RunnerError):
            make_record(
                experiment_id="wrong-metric-workload",
                workload="sparse",
                seed=123,
                slots=8192,
                operations=1000,
                environment_fingerprint="windows-x64-msvc-local",
                practical_threshold_percent=2.0,
                minimum_pairs=2,
                baseline_commit="a" * 40,
                candidate_commit="b" * 40,
                metric_name="take_latency_ns",
                pairs=[],
            )


if __name__ == "__main__":
    unittest.main()
