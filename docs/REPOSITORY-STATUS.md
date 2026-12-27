# SixEra repository code status

Last verified: 2026-12-27

## Product boundary

SixEra is the GTA VI-focused native C++ implementation on the OpenEra C++20 / Windows x64 / D3D12 foundation. OpenEra remains the separate general GameCore project. The native C++ port is incomplete; no GTA VI boot, visual correctness, frame rate, or target-device qualification is claimed.

The pinned VIctory source remains a reference only. Source admissibility, provenance, licence notices, and the prohibition on game-derived content in Git/hosted CI remain hard gates.

## Default-branch baseline

The default branch contains the imported native foundation and the merged work recorded in repository history, including the descriptor/queue lifetime integration and translator fixes. Do not treat every open feature branch as present in `main`. The comparative protocol, result schema/comparator, independent descriptor oracle, candidate benchmark and wave32 translator regression described below are all open PR work; none is part of `main` yet.

## Active comparative-evaluation work

| PR | Scope | Exact-head CI | State |
|---|---|---|---|
| [#26](https://github.com/HelaFaye/SixEra/pull/26) | Comparative correctness/performance protocol | [#52072933060](https://github.com/HelaFaye/SixEra/actions/runs/52072933060) passed | Open draft; targets main |
| [#27](https://github.com/HelaFaye/SixEra/pull/27) | Versioned experiment-result schema and offline comparator with provenance-match enforcement | [#52173940186](https://github.com/HelaFaye/SixEra/actions/runs/52173940186) in progress on head `024b1f0384b171473afe090fe6569efdd696989c`; prior provenance code commit `99cb5e3` is included | Open draft; stacked on #26 |
| [#28](https://github.com/HelaFaye/SixEra/pull/28) | Independent DescriptorDirtySet oracle and concurrent-drain test | [#52084817335](https://github.com/HelaFaye/SixEra/actions/runs/52084817335) passed all four jobs on exact head `c67d24747b225f543f60ced003ccc4d3b3ead22f` | Open draft; stacked on descriptor PR #5 |
| [#29](https://github.com/HelaFaye/SixEra/pull/29) | Test-only atomic-bitset vs mutex-bitmap adapters, oracle-backed deterministic workloads and local paired benchmark runner | Code head `f665093cf1f31a09f505a9353fa1496483af8822` passed all four jobs in [#52172209658](https://github.com/HelaFaye/SixEra/actions/runs/52172209658); latest docs head `7ce9597eb3c3d2e0f357ad2ec64e96f969d66bc1` is in progress in [#52173518430](https://github.com/HelaFaye/SixEra/actions/runs/52173518430) | Open draft; stacked on #28; no local timing data yet |
| [#30](https://github.com/HelaFaye/SixEra/pull/30) | Synthetic RDNA2 wave32 logical-subwave regression covering pixel first-lane, lane-read and lane-count operations | [#52168033964](https://github.com/HelaFaye/SixEra/actions/runs/52168033964) passed all four jobs | Open draft; test-only; no Radeon qualification |

PR #28's earlier formatting-only failures were corrected; exact-head run [#52084817335](https://github.com/HelaFaye/SixEra/actions/runs/52084817335) passed all four jobs on `c67d24747b225f543f60ced003ccc4d3b3ead22f`.

PR #29 has two test-only candidates (the production atomic bitset adapter and an independent mutex bitmap), deterministic sparse/dense/repeated-mark/remove-heavy/concurrent workloads, oracle checks, a separate controlled half-full Take-latency experiment, and a local-only paired runner that writes sanitized v1 records. Prior exact-head run [#52170997133](https://github.com/HelaFaye/SixEra/actions/runs/52170997133) passed all four jobs on `9881082a441b298f8b0817ca0f3aa1aec6121885`. Follow-up head `f665093cf1f31a09f505a9353fa1496483af8822` adds source-review reference inputs and defaults both candidates to `source_admissible: false`; exact-head run [#52172209658](https://github.com/HelaFaye/SixEra/actions/runs/52172209658) passed all four jobs. A supplied review reference is a human attestation only: the runner does not inspect or authenticate the review, and the comparator trusts the resulting boolean. Reviewers must independently verify the reference and exact implementation SHA before trusting eligibility. Hosted CI never runs the performance benchmark; no local timing dataset or winner exists.

PR #30 adds synthetic pixel-shader wave32 regression coverage for `v_readfirstlane_b32`, `v_readlane_b32` and `v_mbcnt_lo_u32_b32`. Exact-head run [#52168033964](https://github.com/HelaFaye/SixEra/actions/runs/52168033964) passed MSVC + Core Check, Clang-CL, formatting/static analysis and compatibility docs. It does not alter translator implementation and does not qualify Radeon/DXIL hardware behavior.

VIctory/Belobug PR [#11](https://github.com/HelaFaye/Belobug-VIctory/pull/11) contains a candidate per-half pixel/vertex `v_readfirstlane_b32` lowering correction (source code commit `ff4b07b`) and synthetic regression. Its current PR branch tip is `9b7a14fb3aed15b1e239702e50204f86ddc3bfb2` (docs-only commits followed the code change). The private workflow is manual-dispatch only and has no exact-tip Windows CI or DXIL/GPU validation yet. SixEra's and OpenEra's passing C++ generated-HLSL regressions are comparative evidence only, not proof of VIctory's Rust/DXIL behavior. The VIctory code candidate remains unvalidated and is not copied into SixEra.

The comparative protocol (#26), schema/comparator (#27), descriptor oracle (#28), benchmark harness (#29) and wave32 test (#30) remain open proposal branches. Their dependency order matters: #27 follows #26; #28 follows descriptor PR #5; #29 follows #28. No production candidate has been changed or selected. The comparator has not yet been run against records from the local benchmark runner.

## Other active runtime work

- Descriptor heap tracking and mirror integration are represented by the descriptor PR chain, including PR #5. PR #28 is based on PR #5's feature head and must not be merged ahead of its dependency.
- Queue capture/budget work (#20), streamed-texture lifetime design (#17), DirectStorage telemetry (#13/#14), and submission scheduling (#4/#10) remain separate open workstreams. Some are stacked on the integration branch rather than `main`; check each PR base before changing or merging dependencies.
- PresentX plane ABI/resource retirement (#12) remains source/policy sensitive and is not included in the comparative work.
- Previously merged PR #1 completed the history-preserving repository import; it did not complete the native VIctory feature port.

## Correctness and performance rules

- Correctness, concurrency, resource lifetime, ordering, and provenance are hard eligibility gates. A faster but incorrect candidate cannot win.
- Compare candidates with identical deterministic workloads and controlled run conditions; report per-run data and uncertainty, not a single best timing.
- Keep title files, captures, replay traces, game-derived logs and reports outside Git and hosted CI. Synthetic slot identifiers and fixtures are permitted.
- Use hosted CI for builds, formatting, deterministic correctness and lightweight tests. Keep heavy benchmarks, GPU suites and actual-title runs local.
- Do not infer GPU or GTA VI performance from a synthetic subsystem benchmark.

## Next sequence

1. Independently verify the baseline and candidate source histories before supplying source-review attestations, then run paired measurements locally on a controlled Windows x64 host and preserve every record.
2. Keep the dependency sequence intact: #26 protocol, #27 schema/comparator, #5 descriptor integration, #28 oracle, then #29 candidate harness.
3. After #29 is CI-green, build and run the benchmark locally on a controlled Windows x64 host, keep result JSON outside the repository, and record the environment/commit IDs exactly.
4. Validate those local records against schema v1 and the #27 comparator before interpreting paired speedup, IQR and bootstrap intervals; do not pick a winner unless correctness/source-admissibility gates pass and the predeclared threshold is met.
5. Add further candidate implementations only after reviewing the first dataset and defining comparable workload semantics; then extend the same oracle-first approach to queue scheduling, streaming and storage.


PR #27's provenance follow-up requires `source_admissible: true` candidates to include `source_provenance.repository`, a full `source_provenance.commit` equal to `implementation_commit`, and a non-empty `source_provenance.port_record`. The schema and comparator enforce this structure; a human must still verify the cited source/licence review because the comparator cannot authenticate a reference string. Current PR #27 head `024b1f0384b171473afe090fe6569efdd696989c` has exact-head CI run #52173940186 in progress. Its earlier code revision `99cb5e31aabdde1489838b6de353eae884bf0a3c` is included in the current head.
