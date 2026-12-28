# SixEra porting progress

Last updated: 2026-12-19

## Repository state

- SixEra was initially empty. OpenEra's source tree was imported via a two-parent commit; the import commit's second parent is the pinned OpenEra base.
- Current work branch: `integration/victory-full-port-20261219`.
- Current branch tip before this documentation update: `8f6617d86ac89be0ffdd97369c028a58ece7f56a`.
- `vendor/VIctory` is a Git submodule pinned to Belobug `8f27949d74de1da2caf8aa597fdcd328b85ea906`, not a copied or flattened source tree.
- The source repo is private. Engineers and CI runners need authorized access to fetch it.
- A prior attempt to clone the private source from GitHub Actions failed with repository-not-found. Do not claim that workflow imported source code.
- A temporary API copy of a handful of source files was superseded by the exact submodule pointer. The authoritative vendor state is the submodule pointer only.

## What is done
- OpenEra source ancestry is preserved.
- VIctory source provenance is pinned by exact submodule commit.
- OpenEra's CONTRIBUTING boundary and SixEra's separate scope are documented.
- Full feature parity has been adopted as the goal, including GTA VI-specific work.
- A subsystem inventory and implementation order are documented in `docs/SIXERA-PORTING-PLAN.md`.
- No VIctory runtime feature has yet been ported into the native C++ SixEra runtime.
- No game data, screenshots, shader dumps or memory dumps have been copied into SixEra.

## CI/build state
- SixEra OpenEra baseline import workflow: run #6, success, exact import branch commit `a83810f9ef736629687f7ec74dcf0fa93549808d`. This job verified the source import branch creation and ancestry only; it is not an OpenEra MSVC/Clang-CL build.
- VIctory source import workflow run #1: failed at private-repository clone. No source code was integrated by that workflow.
- The VIctory submodule pointer exists in the current integration branch; no submodule-aware CI has yet run.
- No C++ Windows build, Rust build, workspace tests, title boot, GPU run, ray-tracing run or controlled performance benchmark has been run in SixEra during this session.

## Source and policy findings
- OpenEra `CONTRIBUTING.md` permits compatibly licensed open-source code with attribution but prohibits copying undocumented console interface layouts from other reverse-engineering projects. Its rules govern OpenEra contributions.
- SixEra is a separate title-specific fork. It may port GPL-compatible VIctory code with attribution and notices; this does not authorize backporting the same material into OpenEra.
- Belobug's asset policy explicitly says `crates/victory-formats/src/bcpack-tables.bin` is not covered by its repository licence. It must not be redistributed or built into SixEra absent a separate permission/licence.
- Belobug's benchmark data describes one Windows 11 / i9-12900K / RX 7900 XTX system. Those timings are reference history, not SixEra results.

## Next actions
1. Give engineers authorized access to the private Belobug submodule; initialize and verify the pinned commit.
2. Run Belobug's Rust formatting, tests and diagnostics build as the reference baseline; ensure the unlicensed BCPack table is not redistributed or linked in any SixEra deliverable.
3. Run OpenEra's Windows MSVC + C++ Core Check, Clang-CL, CTest, formatting, clang-tidy and docs checks on the imported base.
4. Create the full module/feature crosswalk for every VIctory crate/app and each OpenEra C++ subsystem.
5. Start native C++ integration with the highest-impact gaps, preserving source attribution and regression tests.
6. Add root SixEra CI that builds/test the C++ runtime and, when authorized submodule access exists, runs reference Rust checks.
7. Progress through GPU, shader, GTA VI, ray-tracing, replay and release parity gates; update this file after each gate.
## Descriptor pre-submit revalidation seam — 2026-12-21

PR #5 (`feat/descriptor-mirror-runtime-20261219`) is at exact head [`8c61ad9e3155763d53489191bac0716a808414e0`](https://github.com/HelaFaye/SixEra/commit/8c61ad9e3155763d53489191bac0716a808414e0). Exact-head CI [run #50852682284](https://github.com/HelaFaye/SixEra/actions/runs/50852682284) is queued; earlier intermediate runs were cancelled as the branch advanced. Do not claim this change green until all four gates pass on this head.

The descriptor lease now records the admitted generation in each private slot pin and exposes `ValidateForSubmit()`. It acquires shared heap locks in canonical heap-owner order and verifies every pinned slot is still valid at the same generation, remains actively leased, and belongs to a live, non-poisoned, non-closed heap. Merge now sorts and deduplicates its heap-owner set so later validation uses the same stable lock order; pins remain multiplicity-preserving across merged leases so active-pin counts are checked correctly.

`DescriptorSubmissionLease::Heaps()` exposes the exact tracked heaps retained by the lease. The new `ValidateDescriptorSubmissionLease()` helper in `ConsoleDevice.cpp` polls write-watch for every heap in that same lease, then calls `ValidateForSubmit()`. Queue admission must acquire the lease synchronously before the wrapper returns and before asynchronous preparation; the ordered pre-submit callback must call this helper on the admitted lease and reject on false. It must not reacquire a replacement snapshot.

New `DescriptorHeapTrackerTests.cpp` coverage checks validation success, pinned write-watch invalidation/poisoning, heap closure, multi-heap lease validation and merged duplicate pins. The helper still relies on the existing write-watch allocation observability and its limitations: page-granular invalidation is not CPU write protection and cannot stop an unsynchronized raw write after the poll.

This completes the descriptor-specific validation API only. The queue retirement PR still does not hold the real `DescriptorSubmissionLease`; combined queue-batch ownership, actual same-queue fence retention/quarantine for this lease, scheduler wiring and a single combined exact-head CI run remain open. No live D3D12, GPU, title, GTA VI or Orange Pi/MI50 qualification is claimed.

## Comparative evaluation — first subsystem oracle added (2026-12-27)

A focused test-only oracle now exercises the existing DescriptorDirtySet implementation on branch test/descriptor-dirty-set-oracle-20261227, based on the current descriptor integration PR #5 head. The change is deliberately isolated from runtime behavior.

- A deterministic 20,000-operation sequence compares Mark, Remove, All(mask), Part, and Take against an independent std::set<uint32_t> reference model.
- A concurrent writer/two-drainer test verifies that unique marks are neither lost nor returned by more than one drain across concurrent Take() calls.
- The oracle uses fixed seeds and synthetic slot IDs only. It does not read title data, capture traces, or add a benchmark/performance claim.
- Exact-head CI has not yet been verified; this entry records implementation scope, not a passing result.

This is the first subsystem-specific correctness oracle, not yet a comparison between competing implementations. Next: introduce independently selectable implementations behind a narrow test/benchmark adapter, define deterministic sparse/dense and contention workloads, and collect local measurements into comparative experiment v1. Keep the existing atomic bitset as the baseline. Benchmarking must not change the runtime implementation or synchronization contract; correctness and concurrency tests remain hard gates.


## Descriptor dirty-set oracle CI remediation — 2026-12-27

Exact-head run #52081692243 completed with MSVC + Core Check, Clang-CL and compatibility docs passing; the combined clang-format/clang-tidy job failed on the new test file. The clang-tidy findings were limited to:
- C-style array declaration and non-constant C-array indexing for the partition-count choices;
- deterministic fixed-seed PRNG construction (required for reproducible differential-test failures);
- two lock guards that could be const-qualified.

The test was corrected to use `std::array` with bounds-checked `at()`, const lock guards, and a narrowly scoped `NOLINTNEXTLINE(bugprone-random-generator-seed)` whose rationale is deterministic replay. The suppression does not disable unrelated checks. Fix commit: `e630ddce25e94df7dea37c6f82bc0966337e9d13`.

The correction was CI-qualified on final PR #28 head `c67d24747b225f543f60ced003ccc4d3b3ead22f` by run #52084817335: Compatibility docs, MSVC + Core Check, Clang-CL, and clang-format + clang-tidy all passed.


## Comparative candidate benchmark — DescriptorDirtySet (2026-12-27)

A separate successor branch, `feat/descriptor-dirty-set-candidate-bench-20261227`, now adds test-only implementations for the first controlled comparison target:
- `atomic-bitset`: adapter over the existing production `DescriptorDirtySet`.
- `mutex-bitmap`: independently implemented mutex-protected bitmap candidate.

Both candidates implement the same interface and are checked against an independent ordered-set model for deterministic Mark, Remove, All(mask), Part, and Take sequences. A concurrent four-writer/two-drainer test verifies that unique marks are returned exactly once. No production synchronization or runtime behavior is changed.

A local-only `DescriptorDirtySetBench` executable supports sparse, dense, repeated-mark, remove-heavy, and concurrent writer/drainer workloads. Its C++ preflight checks correctness before reporting timings. The Python runner adds warm-up, counterbalanced paired trials (minimum 10 pairs), and writes one PR #27 schema-v1 throughput record per operation workload plus one dedicated controlled half-full Take-latency record (not duplicated across workloads). Result output is local and sanitized; hosted CI runs the runner's pure-Python tests and correctness/build gates, and compile-checks the benchmark under both MSVC and Clang-CL without executing it.

Build is opt-in via `OPENERA_BUILD_BENCHMARKS=ON` (default OFF). Exact local run instructions and metric definitions are in [COMPARATIVE-DIRTY-SET-LOCAL-USE.md](COMPARATIVE-DIRTY-SET-LOCAL-USE.md).

**Current validation boundary (last checked 2026-12-27):** PR #28's repaired oracle is CI-qualified by exact-head run #52084817335 (all four jobs passed). PR #29's run #52086793092 on head `96123511a4d5acb2da8e2195bdc3d06d1bd10f3f` passed compatibility docs and all six Python runner tests, but clang-format failed only on the `VerifySequential` function-signature layout; clang-tidy was skipped. Both compiler jobs configured successfully, but their build steps were cancelled before compilation completed after a branch update. The signature was corrected in commit `991487512c252e8e78001b806b4b57d525b51e20`. This latest head has no observed exact-head Actions run yet. Trigger CI on `feat/descriptor-dirty-set-candidate-bench-20261227` before treating PR #29 as green. No local Windows benchmark, performance dataset, winning candidate, GPU/device behavior, title compatibility, or GTA VI result is claimed.


## Portable DescriptorDirtySet benchmark execution — 2026-12-28

The owner has no local Windows machine; the available local execution paths are Proton or FEX. The main SixEra product remains Windows x64-only. The isolated CPU microbenchmark has no D3D12/Win32 dependency, so PR #29 now adds a separate portable CMake entrypoint under `tools/benchmarks/standalone` that compiles the same benchmark source, adapter header and production `DescriptorDirtySet.cpp`.

The new public Linux x86-64 workflow builds a guest ELF, exercises both candidates through all six correctness smoke workloads, runs the Python paired-runner unit tests, and uploads a 30-day artifact `DescriptorDirtySetBench-linux-x86_64-fex`. A dedicated hosted MSVC Release job also builds and smoke-tests a standalone `.exe` artifact for Proton; it is not the Debug product target.

The Python runner accepts an optional `--launcher` and repeatable `--launcher-arg` prefix. Use `--launcher FEXInterpreter` for the Linux x86-64 guest on ARM64; use `--launcher <path-to-proton> --launcher-arg run` for the Windows executable inside an existing Proton environment. Controlled half-full `Take` invocations use the same launcher prefix. Record distinct environment fingerprints for Proton and FEX: an FEX result is an x86-64 guest measurement under the recorded FEX configuration, not native ARM64 performance.

These smoke jobs are correctness/build evidence only. No paired timing dataset or candidate winner exists. The benchmark is CPU-only and does not exercise MI50 GPU behavior.
