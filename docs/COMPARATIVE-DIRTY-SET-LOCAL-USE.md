# Local DescriptorDirtySet comparison

**Status:** Executable test/benchmark scaffolding passed all four exact-head CI jobs on PR #29 head `f665093cf1f31a09f505a9353fa1496483af8822` (run [#52172209658](https://github.com/HelaFaye/SixEra/actions/runs/52172209658)). The benchmark has not been executed on a Windows host. No timing result is available and no candidate is selected.

## Candidate implementations

The comparison is deliberately limited to two test-only adapters:

- `atomic-bitset` wraps the existing `DescriptorDirtySet` implementation from the descriptor integration base.
- `mutex-bitmap` is an independently implemented mutex-protected 64-bit bitmap.

Both expose the same Mark, Remove, All(mask), Part, Take and Size operations. The production descriptor implementation and synchronization path are unchanged. A separate ordered-set model checks each sequential workload; the concurrent writer/drainer workload checks that every uniquely marked slot is returned exactly once.

## Build

Use a local Windows x64 developer environment with the same MSVC or Clang-CL toolchain as the native project. The benchmark is opt-in and does not build as part of the default local configuration. Hosted CI explicitly enables the target to compile it under MSVC and Clang-CL, but never executes it:

```powershell
cmake -B build-bench -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENERA_BUILD_TESTS=OFF -DOPENERA_BUILD_BENCHMARKS=ON
cmake --build build-bench --target DescriptorDirtySetBench
```

With the Ninja single-configuration build shown above, the executable is `build-bench/DescriptorDirtySetBench.exe`.

## Run paired local trials

The runner validates each executable response, performs warm-up runs (two per candidate by default), and executes at least ten paired measured repetitions in an ABBA/BAAB counterbalanced cycle. Each candidate receives identical seed, slot-count, operation-count and workload inputs within a pair.

```powershell
python tools/benchmarks/run_descriptor_dirty_set.py `
  --benchmark build-bench/DescriptorDirtySetBench.exe `
  --output-dir D:\SixEra-Benchmark-Results `
  --candidate-commit <40-character-candidate-commit> `
  --environment-fingerprint <sanitized-environment-id> `
  --practical-threshold-percent <predeclared-threshold> `
  --baseline-source-review <completed-baseline-review-reference> `
  --candidate-source-review <completed-candidate-review-reference>
```

The default baseline commit is the exact descriptor PR #5 feature head used when this adapter branch was created: `bc09bca77583ccc173b1b1d23dbddab2538ff29b`. Override `--baseline-commit` when the baseline changes; do not silently compare against a different production revision.

## Source provenance and eligibility

**Atomic baseline**

- Candidate implementation commit: `bc09bca77583ccc173b1d1d23dbddab2538ff29b` (descriptor PR #5 feature head).
- Upstream source: HelaFaye/Belobug-VIctory commit `8f27949d74de1da2caf8aa597fdcd328b85ea906`, path `crates/victory-gpu/src/descriptor/host.rs`, licensed GPL-3.0-or-later.
- SixEra's port record is in `docs/PORTING-DECISIONS.md`, under “Port record: descriptor dirty-slot and generation-record primitives”. It states that the imported material is the generic atomic bitmap/masked scan/partition/drain and generation-record/striped-lock primitives; it excludes title layouts, undocumented console interface mappings and proprietary descriptor bytes.
- PR #5 composes SixEra PRs #2 and #3. The C++ header retains the upstream source/license notice.

**Mutex candidate**

- Candidate implementation: `MutexBitmapAdapter` in `tests/DescriptorDirtySetAdapters.h`, introduced in PR #29. The implementation is a separately written, test-only bitmap using `std::vector<uint64_t>` and one `std::mutex`; it does not copy the VIctory Rust implementation and does not replace production code.
- Use the exact commit SHA containing the adapter as `--candidate-commit`. At this checkpoint PR #29 head `f665093cf1f31a09f505a9353fa1496483af8822` includes it.
- Its locking granularity intentionally differs: mutex operations hold one lock across the full bitmap operation, whereas the atomic baseline operates on individual 64-bit words. That is part of the candidate trade-off, not an accidental equivalence claim.

For an eligibility attestation, review the atomic port record against its cited VIctory source and the exact mutex adapter code at the chosen commit. The runner does **not** fetch, authenticate, or semantically validate a supplied review reference. A non-empty reference merely records an operator's explicit attestation and sets `source_admissible`; the PR #27 comparator trusts that boolean. Do not supply either reference until a human reviewer has checked the source, license boundary and exact commit. Suggested stable review references are:

- Baseline: `docs/PORTING-DECISIONS.md#port-record-descriptor-dirty-slot-and-generation-record-primitives`
- Mutex: `tests/DescriptorDirtySetAdapters.h#MutexBitmapAdapter` in the reviewed PR #29 source revision.


The runner does not assume source eligibility. When either review reference is omitted, that candidate's `source_admissible` field is `false`, and the comparator will not select it for performance ranking. Supply a reference only after the specific implementation commit has passed a separate source/provenance review. The record stores the reference in `source_provenance.port_record` with the exact implementation commit. Use a sanitized repository document or PR reference, never a workstation path or title-derived identifier.

Available workloads are `sparse`, `dense`, `repeated-mark`, `remove-heavy`, and `multi-writer-drainer`. The default run exercises all five with a fixed seed and 8,192 slots. Sequential workloads make 50,000 operation attempts; the concurrent workload makes one unique mark per slot and drains while writers are active. Change workload inputs only before the run and preserve the exact values for repetition.

The runner writes one `operations_per_second` (higher-is-better) experiment record per selected operation workload. It then invokes the executable separately with `--workload controlled-half-full-take` and writes one `take_latency_ns` (lower-is-better) experiment for that half-populated bitmap drain. This invocation has its own correctness preflight and timed Take; it does not reuse correctness state or measurements from an operation-stream workload.

These are independent experiments; do not combine them into one score. The concurrent workload's throughput includes thread startup and the writer/drainer execution, and counts successful unique-slot marks. The separate drain-latency measurement is not the same as total concurrent-drain completion time.

The JSON records use the v1.0.0 schema introduced by PR #27 and can be passed to `tools/compare_experiments.py` once that schema/comparator branch is integrated. Preserve raw records. Do not manually discard slow or failed runs. If a candidate fails an oracle, its run records carry a correctness failure and it is ineligible regardless of timing.

## Evidence boundaries

- All committed fixtures, slots, and workloads are synthetic. The executable reads no title files, screenshots, game captures, traces, memory dumps or caches.
- The performance benchmark is local-only. `OPENERA_BUILD_BENCHMARKS` defaults to OFF; hosted CI enables the option only to compile-check the executable and run correctness/runner tests. It does not execute the benchmark.
- These microbenchmarks compare the adapters and workload shapes only. They do not establish D3D12 descriptor-mirror correctness, GPU behavior, queue/fence lifetime correctness, actual-title compatibility, RK3588/MI50 performance, or GTA VI performance.
- A winning result requires all required correctness tests to pass, at least ten paired runs, the predeclared threshold and uncertainty analysis, and no unacceptable regression. The known-good atomic baseline remains the default until that evidence is reviewed.
