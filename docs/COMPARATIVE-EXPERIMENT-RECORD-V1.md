# Comparative experiment record v1

The machine-readable contract is
[comparative-experiment-v1.schema.json](schemas/comparative-experiment-v1.schema.json).
The offline implementation is [compare_experiments.py](../tools/compare_experiments.py).

A record contains one experiment, a known-good baseline, independently selectable candidates, and paired run records. Each run records its correctness result before its performance measurement is considered. Implementation commits are full Git object IDs; donor provenance is separate from the implementation revision. A candidate marked `source_admissible: true` must include `source_provenance.repository`, `source_provenance.commit`, and `source_provenance.port_record`; the provenance commit must exactly match `implementation_commit`. An ineligible candidate may omit the object. This is a structural consistency check only: the comparator cannot authenticate the referenced review, so a human must verify it before marking a candidate admissible.

## Minimal synthetic example

The following is illustrative metadata only; values are not benchmark claims.

~~~json
{
  "schema_version": "1.0.0",
  "experiment": {
    "id": "synthetic-example-001",
    "subsystem": "synthetic-copy",
    "workload_id": "sha256:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "environment_fingerprint": "ci-windows-x64",
    "primary_metric": {
      "name": "operation_latency",
      "unit": "ms",
      "direction": "lower_is_better"
    },
    "baseline_candidate_id": "baseline",
    "practical_threshold_percent": 2.0,
    "minimum_pairs": 10
  },
  "candidates": [
    {
      "id": "baseline",
      "implementation_commit": "1111111111111111111111111111111111111111",
      "source_admissible": true,
      "source_provenance": {
        "repository": "example/baseline",
        "commit": "1111111111111111111111111111111111111111",
        "port_record": "docs/provenance/baseline.md"
      }
    },
    {
      "id": "candidate-a",
      "implementation_commit": "2222222222222222222222222222222222222222",
      "source_admissible": true,
      "source_provenance": {
        "repository": "example/candidate-a",
        "commit": "2222222222222222222222222222222222222222",
        "port_record": "docs/provenance/candidate-a.md"
      }
    }
  ],
  "runs": [
    {
      "pair_id": "pair-00",
      "candidate_id": "baseline",
      "valid": true,
      "correctness": {
        "status": "pass",
        "required_tests": 10,
        "passed_tests": 10,
        "failed_tests": 0,
        "oracle_id": "synthetic-oracle-v1"
      },
      "measurements": { "primary": 10.0 },
      "measured_samples": 100
    },
    {
      "pair_id": "pair-00",
      "candidate_id": "candidate-a",
      "valid": true,
      "correctness": {
        "status": "pass",
        "required_tests": 10,
        "passed_tests": 10,
        "failed_tests": 0,
        "oracle_id": "synthetic-oracle-v1"
      },
      "measurements": { "primary": 8.0 },
      "measured_samples": 100
    }
  ]
}
~~~

The schema permits only sanitized experiment metadata and numeric measurements. Do not put title names/build IDs, file paths, asset offsets, captures, replay payloads, raw traces, process addresses, or game-derived content into a record intended for Git, CI, a PR, or a public report. Keep real-title records and their inputs in the approved local/private location.

## Comparator behavior

Run:

~~~powershell
python tools/compare_experiments.py path/to/experiment.json --output comparison.json
python -m unittest discover -s tools/tests -p test_compare_experiments.py -v
~~~

- The comparator validates schema version, full implementation SHAs, candidate identity, unique paired run IDs, correctness counts, positive finite measurements, and explicit invalidation reasons. An admissible candidate also requires a non-empty provenance repository and port-record reference, plus a full provenance commit SHA equal to its implementation commit.
- A correctness failure, not_run status, or source-admissibility failure blocks that candidate from performance selection. A fast incorrect candidate is never ranked. The provenance reference is not independently authenticated by the comparator; reviewers must verify it before setting the admissibility flag.
- Invalidated runs are retained in the input with a reason and excluded from paired performance calculations. They do not silently disappear.
- Pairing uses pair_id; only valid pairs present for both baseline and candidate are measured. The minimum paired-run floor defaults to 10 and is explicit in the experiment.
- Speedup is a paired ratio with direction normalized so values above 1 favour the candidate. The report includes median speedup, IQR, and a deterministic 95% percentile-bootstrap interval over paired ratios.
- A candidate is called faster only when the interval clears the predeclared practical-improvement threshold. Otherwise the result is no demonstrated win. This bootstrap is a first offline analysis implementation, not a substitute for the protocol's later power/variance review.
- The output is an analysis artifact, not a qualification certificate. It does not capture metrics, execute workloads, establish an oracle, or qualify Windows D3D12, a GPU, a title, or any target device.
