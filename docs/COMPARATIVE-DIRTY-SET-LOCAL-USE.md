# Local DescriptorDirtySet comparison

**Status (2026-12-28):** PR #29 head `acd2ee81416e683ee9ca7f47a2faba8544762ec4` has a green portable workflow [#52253380738](https://github.com/HelaFaye/SixEra/actions/runs/52253380738): Linux/FEX build, all correctness smoke workloads, runner unit tests and ELF artifact upload passed; Windows/Proton Release build, all correctness smoke workloads and EXE artifact upload passed. The follow-up fixed the original workflow's misplaced Linux-artifact upload step. The run published [Linux/FEX artifact 18032722766](https://github.com/HelaFaye/SixEra/actions/runs/52253380738/artifacts/18032722766) and [Windows/Proton artifact 18031698547](https://github.com/HelaFaye/SixEra/actions/runs/52253380738/artifacts/18031698547), both retained through 2027-01-27. The separate PR build/test/format workflow is still running at the time of this update. Earlier exact-head MSVC/Clang-CL/format/runner checks passed on `aa0987533d4fbbc927337d150cc3296706819c37` in [#52222212358](https://github.com/HelaFaye/SixEra/actions/runs/52222212358). These hosted runs are correctness/build checks only, not performance results. No paired local timing dataset exists and no candidate is selected.

## Candidate implementations

The comparison is deliberately limited to two test-only adapters:

- `atomic-bitset` wraps the existing `DescriptorDirtySet` implementation from the descriptor integration base.
- `mutex-bitmap` is an independently implemented mutex-protected 64-bit bitmap.

Both expose the same Mark, Remove, All(mask), Part, Take and Size operations. The production descriptor implementation and synchronization path are unchanged. A separate ordered-set model checks each sequential workload; the concurrent writer/drainer workload checks that every uniquely marked slot is returned exactly once.

## Build and run without a local Windows installation

The main SixEra product remains Windows x64/MSVC or Clang-CL only. The isolated dirty-set microbenchmark has no D3D12 or Win32 dependency, so it has a separate portable CMake entrypoint at `tools/benchmarks/standalone/CMakeLists.txt`. This does not relax the product's Windows-only build constraint.

Hosted CI provides two artifacts:

- `DescriptorDirtySetBench-windows-x64-proton`: a standalone Windows x64 Release executable built by MSVC in a dedicated hosted job; run through the user's established Proton environment.
- `DescriptorDirtySetBench-linux-x86_64-fex`: a Linux x86-64 ELF built by the portable workflow; run on ARM64 Linux through FEX.

For a Linux x86-64 guest on an ARM64 host, download/extract the Linux artifact, make the downloaded ELF executable, and run the paired runner with this launcher prefix:

```bash
chmod +x ./DescriptorDirtySetBench
python3 tools/benchmarks/run_descriptor_dirty_set.py \
  --benchmark ./DescriptorDirtySetBench \
  --launcher FEXInterpreter \
  --output-dir ./descriptor-dirty-set-results \
  --candidate-commit <40-character-candidate-commit> \
  --environment-fingerprint <cpu-os-kernel-fex-version> \
  --practical-threshold-percent <predeclared-threshold> \
  --baseline-source-review <completed-baseline-review-reference> \
  --candidate-source-review <completed-candidate-review-reference>
```

For the Windows artifact under Proton, point `--benchmark` at the downloaded `.exe` and use `--launcher <path-to-proton> --launcher-arg run`. Run inside the Proton environment/prefix already configured on the machine. The Python runner itself remains native to Linux.

Launcher arguments are prepended to the benchmark path and normal arguments; they are not interpreted by a shell. FEX and Proton results must use distinct environment fingerprints and must not be combined in one comparison. An FEX result measures the x86-64 guest workload under that exact FEX configuration, not native ARM64 performance. The benchmark is CPU-only and does not exercise the MI50 GPU.

The portable workflow builds Linux x86-64 with the hosted GNU toolchain and Windows x64 Release with MSVC. Both artifacts are smoke-tested with the same script, which invokes both candidates over all six workloads and requires the executable's correctness preflight to pass. The Python runner unit tests run in the Linux job. The existing primary CI separately checks the normal MSVC/Clang-CL product builds. These are correctness/build checks only, not performance measurements.

## Run paired local trials

The runner validates each executable response, performs warm-up runs (two per candidate by default), and executes at least ten paired measured repetitions in an ABBA/BAAB counterbalanced cycle. Each candidate receives identical seed, slot-count, operation-count and workload inputs within a pair. Use the launcher prefix above when invoking through FEX or Proton.

```bash
python3 tools/benchmarks/run_descriptor_dirty_set.py \
  --benchmark ./DescriptorDirtySetBench \
  --launcher FEXInterpreter \
  --output-dir ./descriptor-dirty-set-results \
  --candidate-commit <40-character-candidate-commit> \
  --environment-fingerprint <cpu-os-kernel-fex-version> \
  --practical-threshold-percent <predeclared-threshold> \
  --baseline-source-review <completed-baseline-review-reference> \
  --candidate-source-review <completed-candidate-review-reference>
```

The default baseline commit is the exact descriptor PR #5 feature head used when this adapter branch was created: `bc09bca77583ccc173b1b1d23dbddab2538ff29b`. Override `--baseline-commit` when the baseline changes; do not silently compare against a different production revision.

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
- Hosted CI builds the standalone Linux x86-64 executable and runs short correctness smoke workloads; the existing Windows MSVC/Clang-CL build jobs publish their x64 executable artifacts. CI does not collect paired performance timings. Full paired experiments remain local and use Proton or FEX as documented above.
- These microbenchmarks compare the adapters and workload shapes only. They do not establish D3D12 descriptor-mirror correctness, GPU behavior, queue/fence lifetime correctness, actual-title compatibility, RK3588/MI50 performance, or GTA VI performance.
- A winning result requires all required correctness tests to pass, at least ten paired runs, the predeclared threshold and uncertainty analysis, and no unacceptable regression. The known-good atomic baseline remains the default until that evidence is reviewed.
