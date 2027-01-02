# SixEra repository code status

Last verified: 2026-12-27

## Product boundary

SixEra is the GTA VI-focused native C++ implementation on the OpenEra C++20 / Windows x64 / D3D12 foundation. OpenEra remains the separate general GameCore project. The native C++ port is incomplete; no GTA VI boot, visual correctness, frame rate, or target-device qualification is claimed.

The pinned VIctory source remains a reference only. Source admissibility, provenance and licence notices remain hard gates. Game-derived content stays out of Git/issues/PRs and plaintext CI storage; the protected encrypted real-title CI exception is defined in `docs/ASSET-POLICY.md` and is not yet configured or exercised.

## Default-branch baseline

The default branch contains the imported native foundation and the merged work recorded in repository history, including the descriptor/queue lifetime integration and translator fixes. Do not treat every open feature branch as present in `main`. In particular, the comparative-evaluation documentation, experiment schema/comparator and new descriptor oracle described below remain open PR work.

## Active comparative-evaluation work

| PR | Scope | Exact-head CI | State |
|---|---|---|---|
| [#26](https://github.com/HelaFaye/SixEra/pull/26) | Comparative correctness/performance protocol | [#52072933060](https://github.com/HelaFaye/SixEra/actions/runs/52072933060) passed | Open draft; targets main |
| [#27](https://github.com/HelaFaye/SixEra/pull/27) | Versioned experiment-result schema and offline comparator | [#52073881293](https://github.com/HelaFaye/SixEra/actions/runs/52073881293) passed | Open draft; stacked on #26 |
| [#28](https://github.com/HelaFaye/SixEra/pull/28) | Independent DescriptorDirtySet oracle and concurrent-drain test | [#52081561383](https://github.com/HelaFaye/SixEra/actions/runs/52081561383) failed clang-format on the preceding head; a formatting correction is on head `602e0f100795b6b759145efea2c0466a602ea5e1`, awaiting its own CI run | Open draft; stacked on descriptor PR #5 |

PR #28 runs [#52080560580](https://github.com/HelaFaye/SixEra/actions/runs/52080560580) and [#52081561383](https://github.com/HelaFaye/SixEra/actions/runs/52081561383) both failed only clang-format; compatibility docs passed, and the MSVC + Core Check and Clang-CL build/test jobs passed on #52081561383. The declaration was adjusted again at exact head `602e0f100795b6b759145efea2c0466a602ea5e1`. The replacement exact-head workflow [#52081692243](https://github.com/HelaFaye/SixEra/actions/runs/52081692243) is in progress, so the oracle is not yet CI-verified.

The comparative protocol and result comparator are foundations, not a completed benchmark system. There is not yet a competing-implementation adapter, deterministic benchmark driver, local performance dataset, or actual-title A/B qualification.

## Other active runtime work

- Descriptor heap tracking and mirror integration are represented by the descriptor PR chain, including PR #5. PR #28 is based on PR #5's feature head and must not be merged ahead of its dependency.
- Queue capture/budget work (#20), streamed-texture lifetime design (#17), DirectStorage telemetry (#13/#14), and submission scheduling (#4/#10) remain separate open workstreams. Some are stacked on the integration branch rather than `main`; check each PR base before changing or merging dependencies.
- PresentX plane ABI/resource retirement (#12) remains source/policy sensitive and is not included in the comparative work.
- Previously merged PR #1 completed the history-preserving repository import; it did not complete the native VIctory feature port.

## Correctness and performance rules

- Correctness, concurrency, resource lifetime, ordering, and provenance are hard eligibility gates. A faster but incorrect candidate cannot win.
- Compare candidates with identical deterministic workloads and controlled run conditions; report per-run data and uncertainty, not a single best timing.
- Keep title files, captures, replay traces, game-derived logs and reports out of Git and plaintext hosted CI storage. Synthetic slot identifiers and fixtures remain permitted in routine CI; protected real-title jobs follow `docs/ASSET-POLICY.md`.
- Use hosted CI for builds, formatting, deterministic correctness and lightweight tests. Keep heavy benchmarks, GPU suites and actual-title runs local.
- Do not infer GPU or GTA VI performance from a synthetic subsystem benchmark.

## Next sequence

1. Get PR #28's corrected exact-head CI run green.
2. Add a test-only candidate adapter with the existing atomic bitset as baseline and an independent alternative; do not change production synchronization merely to improve a benchmark.
3. Add deterministic sparse, dense, repeated-mark, remove-heavy and multi-writer/drainer workloads.
4. Run correctness/oracle tests before collecting local timings.
5. Emit sanitized comparative-experiment v1 records and feed them to PR #27's comparator.
6. Expand the same methodology to queue scheduling, streaming and storage only after subsystem-specific oracles exist.
