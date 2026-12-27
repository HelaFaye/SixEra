# Comparative evaluation protocol

**Status:** Proposed evaluation contract for SixEra's porting and optimization work. This document defines how candidate approaches are compared; it does not claim that a benchmark runner, replay harness, or GTA VI qualification is already implemented.

## Objective

Measure competing implementations against the **same correctness oracle, workload, build conditions, and target platform**, then select the fastest approach that satisfies the required accuracy and compatibility gates.

The objective is not to reproduce a PortWatch score, maximize one overlay number, or prefer a donor because it is highly ranked. PortWatch VI is a discovery and triage input. A donor implementation becomes a candidate only after its exact source revision, licence, provenance, asset restrictions, and technical applicability have been reviewed.

The evaluation must answer, for each subsystem:

1. Does the candidate produce the correct result and preserve required runtime invariants?
2. How much faster or slower is it than the current native baseline on the target workload?
3. What resource cost, stability risk, or regression accompanies that result?
4. Is the observed difference repeatable and large enough to justify the added complexity?
5. Which candidate is best for each target platform/workload, and are there trade-offs that prevent a single global winner?

**Correctness is a gate, not a performance score.** A faster candidate that fails a required correctness test is not eligible to win.

## Project boundaries

- **SixEra** owns the broad comparative porting and optimization work: title-focused profiles, renderer experiments, benchmarks, replay, and patches on the OpenEra C++ foundation.
- **OpenEra** remains the general GameCore project. An OpenEra backport is a separate candidate and must independently satisfy its original `CONTRIBUTING.md`, clean-room requirements, source provenance, regression tests, and CI. A SixEra result does not make a change eligible for OpenEra.
- **PortWatch VI** helps discover candidate repositories and techniques. Use the actual source repository, immutable commit, file path, author notices, and licence for every candidate. A scoreboard rank is neither a correctness oracle nor performance evidence.
- **repack.upload** is a policy-checked fixture-delivery service. It may deliver only the exact data classes and test purpose that the consuming repository permits and that the authorization explicitly covers. It does not choose algorithms, run the benchmark, certify an implementation, or override a repository's asset policy.

SixEra's current policy prohibits game content and game-derived captures in GitHub CI, issues, and pull requests. Use synthetic fixtures in CI. Keep actual-title inputs, title caches, replay traces, screenshots/captures, raw profiles, and reports containing game data outside the worktree and CI. Actual-title qualification is performed locally with a title the owner is authorized to use. The broker does not create an exception to this rule.

## Candidate model and provenance

Every experiment must name:

- **Baseline:** the current known-good native SixEra implementation for the same feature and target platform.
- **Candidate(s):** each independently selectable approach being compared. Include the exact SixEra implementation commit and, where applicable, donor repository, immutable donor commit, source path, original author/notices, licence, and port record.
- **Oracle:** the independent specification, expected output, synthetic fixture, or validated reference result used to decide correctness.
- **Workload:** an immutable or content-identified input set, scenario/replay, configuration, seed, and duration/operation count.
- **Target:** the exact platform/backend/hardware and software stack on which the result is intended to apply.

A candidate is not admitted to benchmarking until source-admissibility, licence, provenance, and data-policy checks pass. In a v1 result record, `source_admissible: true` additionally requires `source_provenance` with non-empty `repository`, full `commit`, and `port_record` fields; `source_provenance.commit` must exactly match the candidate's `implementation_commit`. A false flag may omit that object. The schema and comparator enforce this structural contract, but do not fetch, authenticate, or prove the truth of the referenced review. A human reviewer must independently verify the cited source, licence boundary, restrictions, and exact implementation SHA before setting the flag to true. A non-empty reference string is an attestation, not proof of approval. Do not benchmark or import restricted material as a workaround for missing source access. Keep public API/specification facts, compatible source code, independently observed title behavior, inference, and unknowns distinct.

Use a stable experiment ID and candidate IDs such as `baseline`, `candidate-a`, and `candidate-b`. Keep implementation SHA and donor SHA as separate fields. Preserve the baseline commit and build configuration so a later run can reproduce the comparison.

## Evaluation levels

Use the cheapest level that can answer the question, then advance only after it passes.

| Level | Evaluation | What it establishes | What it does not establish |
|---|---|---|---|
| 0 | Unit/property tests with deterministic synthetic inputs | Local semantics, bounds, arithmetic, ordering, state transitions, and failure behavior | End-to-end runtime behavior or performance on a real device |
| 1 | Differential tests against an independent oracle or a separately validated implementation | Output agreement and quantified error on the tested domain | That the oracle is universally correct or that a full title works |
| 2 | Focused microbenchmark | Cost of one isolated operation under a controlled input distribution | Whole-runtime or title-level benefit |
| 3 | Integrated synthetic workload or deterministic replay | Interaction with queues, resource lifetime, cache, memory, and subsystem boundaries | Actual-title compatibility or device-specific performance unless run on that device |
| 4 | Local target-device/title qualification | Behavior and performance for the exact title/build, scene/replay, hardware and settings recorded | General performance on other titles, builds, drivers or devices |

Levels 0–3 can use hermetic synthetic data in CI where appropriate. Keep heavy GPU tests, long benchmarks, and title runs local, as required by the repository guidance. A CI build or unit-test pass is not a performance qualification.

## Correctness and accuracy gates

Define the expected behavior and acceptance criteria **before** measuring candidate performance. Do not select tolerances after seeing which candidate wins.

### Oracle hierarchy

Prefer, in order:

1. Public API, file-format, or ISA specification with an independently authored expected result.
2. Deterministic synthetic fixtures with explicit expected outputs and boundary cases.
3. A separately validated implementation whose result has itself been checked against the public contract.
4. Controlled observation of a title the user owns, only where the behavior is undocumented and the repository's clean-room procedure permits it.

A donor implementation is not automatically ground truth. If two donors disagree, preserve the disagreement as an open question and derive an independent test from public semantics or controlled observation; do not simply choose the more popular result.

### Correctness dimensions

Select the applicable dimensions for each experiment:

- **Functional result:** exact output, API return/status, state transition, ordering, and externally visible side effects.
- **Numerical accuracy:** exact bit-pattern/rounding behavior where specified; otherwise predeclared absolute, relative, and/or ULP tolerances. Cover signed zero, NaN/Inf, subnormals, overflow, underflow, ties, and boundary values where relevant.
- **Graphics fidelity:** deterministic synthetic render/readback comparisons in CI; compare dimensions, format, color-space and alpha semantics, exact pixels where deterministic, and predeclared per-channel/error metrics where cross-backend floating-point differences are expected. Actual-title image captures stay local and require visual review as well as numeric summaries.
- **Runtime invariants:** queue submission order, barriers, fences, descriptor/resource lifetime, allocator reuse, aliasing, memory residency, no lost work, no use-after-free, and safe device-removal/failure behavior.
- **Coverage:** tested operation types, input classes, boundary cases, hardware capabilities and fallback paths. A passing subset must not be represented as full subsystem parity.

A required correctness failure, crash, data corruption, lost operation, invalid lifetime, or unhandled device-removal path blocks the candidate. Record mismatch counts, categories, worst-case error, and test coverage; do not collapse them into an averaged accuracy percentage that can hide a catastrophic case.

Where approximation is intentional, define the allowed error and workload domain explicitly. Report the full error distribution and worst case. If a candidate is accurate only for a narrower domain, label it as such and keep it behind a capability/configuration gate.

## Performance measurement

Choose one or more **primary metrics** and a short list of secondary metrics for each experiment before the run. Do not select whichever metric happens to favor a candidate afterward.

Possible metrics include:

| Area | Primary/secondary measures |
|---|---|
| Frame/render path | Frame time, P50/P95/P99, maximum, 1% low, frames completed, dropped/missed frames |
| CPU and scheduling | Wall time, per-thread CPU time, preparation latency, queue wait, submit latency, worker utilization, context/synchronization overhead |
| GPU | GPU execution time, queue idle/stall time, occupancy/utilization where reliable, dispatch/draw throughput, copy/compute overlap |
| Shader/pipeline | Compile latency, cache hit/miss rate, pipeline creation latency, warm-up duration, shader translation throughput |
| Storage/streaming | Read/write throughput, I/O latency distribution, bytes moved, upload/readback latency, page/mip residency, eviction and re-fetch counts |
| Memory | Peak and retained host memory, VRAM, allocation count/size, fragmentation, reservation failures, copy-buffer residency |
| Interconnect | Host↔GPU bytes, transfer throughput, PCIe/link utilization and stall time where the platform exposes reliable counters |

Keep distinct quantities distinct. For example, CPU source-operation duration is not physical-device service latency; queued GPU time is not CPU wall time; overlapping per-bucket durations must not be summed as if they were disjoint. Record counter source and limitations.

Separate these conditions rather than mixing them into one result:

- cold start versus warm start;
- cold shader/pipeline cache versus warm cache;
- cold storage cache versus warm storage cache;
- CPU-bound versus GPU-bound workloads;
- steady-state throughput versus startup/first-use latency;
- isolated microbenchmark versus integrated workload.

Keep resolution, display mode, refresh/VSync, quality settings, frame generation, shader-cache policy, memory budget, and other relevant switches fixed. Any intentional change is a separate experiment factor.

## Controlled A/B protocol

For each target platform:

1. Freeze the baseline and candidate commits, compiler/toolchain, build type, compiler options, feature flags, and dependency revisions.
2. Freeze the workload identity: input digest or private content identifier, scenario/replay ID, seed, iteration count, duration, and settings.
3. Record the complete environment: OS/kernel, CPU, GPU/adapter identity, memory, driver/runtime/API/backend, firmware where relevant, power profile, clocks/thermals, resolution, and storage/interconnect topology.
4. Preflight the machine. Close unrelated workloads and verify that the expected adapter/backend is actually selected. Record any limitation or unavailable counter.
5. Run a fixed warm-up for every candidate. Keep cold and warm experiments separate; never include warm-up samples in the measured set.
6. Counterbalance or randomize candidate order (for example, ABBA/BAAB blocks) to reduce thermal, clock, and background-load bias. Use paired runs with the same workload inputs.
7. Use at least **10 measured paired repetitions** for a qualification comparison. Use 30 or more when variance is high, the expected gain is small, or confidence intervals remain inconclusive. Smaller runs may be labelled exploratory but cannot establish a winner.
8. For frame-time distribution qualification, collect enough frames per run to make the selected tail metric meaningful. Treat P95/P99 sample floors in an overlay as diagnostic availability thresholds, not proof that a short run has statistically stable tail estimates. For P99 comparisons, target at least 1,000 measured frames per run and report the sample count.
9. Preserve individual-run results. Report the median, spread (IQR and/or standard deviation as appropriate), and a 95% confidence interval for the paired difference or speedup. Do not pool every frame from every run and treat them as independent repetitions.
10. Repeat any surprising result with a clean rebuild and a fresh run. Record failures and outliers; do not silently discard them. Exclude a run only for a predeclared invalidation reason such as a background process, thermal throttle outside the accepted envelope, or failed instrumentation, and retain the exclusion record.

Use the same measurement method and instrumentation for all candidates. If profiling instrumentation materially changes runtime cost, quantify that overhead separately and use the same instrumented/production configuration for both sides. Do not disable synchronization, validation, correctness checks, or cleanup to improve a performance result.

## Selection rule

A candidate can be selected only when all of these are true:

1. **Admissible:** provenance, licence, data, and repository policies are satisfied.
2. **Correct:** all mandatory correctness gates pass on the defined input domain, with errors within predeclared tolerances.
3. **Repeatable:** the result is reproducible under the same workload/environment and the confidence interval is sufficiently narrow for the decision.
4. **Faster in the intended use:** the primary performance metric improves by more than the experiment's predeclared practical threshold, and the paired confidence interval supports that improvement.
5. **No unacceptable regression:** secondary metrics, resource limits, stability, cold-start behavior, and other required target workloads remain within their predeclared bounds.

Do not create a universal weighted score unless the workload mix and weights have been agreed and recorded before benchmarking. When candidates trade frame time against memory, startup, throughput, fidelity, or another metric, show the Pareto frontier and the per-workload results. A candidate may be the winner on one device/backend or workload and not another.

When correctness is equivalent and confidence intervals overlap the practical threshold, report **no demonstrated winner** and retain the known-good baseline. When both pass, one is measurably faster, and neither has an unacceptable regression, choose the faster candidate. If one is more accurate but slightly slower, report the trade-off rather than hiding it in a composite score.

A default optimization should not be enabled based on one benchmark. Keep alternatives selectable until correctness and representative-workload qualification are complete. Record rollback/fallback behavior.

## Result record and reproducibility

Keep one machine-readable result record per candidate/run, plus a comparison summary. At minimum record:

- schema version, experiment ID, date, subsystem, hypothesis and primary metric;
- candidate ID, implementation commit, donor/source commit/path/licence, and port-record reference;
- baseline commit and configuration;
- workload/scenario ID, input digest or private identifier, seed, settings and run duration;
- correctness oracle identity, test counts, pass/fail counts, error summaries and coverage flags;
- platform/environment metadata and observed adapter/backend;
- warm-up count, measured repetitions, candidate order, sample counts and invalidation/exclusion reasons;
- per-run primary and secondary measurements, aggregates, spread, confidence interval and practical threshold;
- decision: selected, rejected, inconclusive, or platform/workload-specific; reviewer and rationale.

Raw traces, replay inputs, title logs, profiles and captures remain in their approved local/private location. Public records may contain only sanitized, non-sensitive aggregate metrics explicitly classified as shareable. Do not export title-relative paths, asset offsets, process addresses, private title/build identifiers, raw screenshots, or game data as part of a benchmark report.

A compact comparison should make the decision obvious without discarding evidence:

| Candidate | Correctness gate | Primary metric | 95% CI / spread | Memory/resource cost | Decision |
|---|---|---:|---|---:|---|
| Baseline | Pass/Fail | value + unit | interval | value + unit | Retain/reference |
| Candidate A | Pass/Fail | value + unit | interval | value + unit | Selected/rejected/inconclusive |
| Candidate B | Pass/Fail | value + unit | interval | value + unit | Selected/rejected/inconclusive |

Do not fill this table with estimates. Missing evidence is recorded as not measured.

## PortWatch VI candidate application

Apply the protocol to one subsystem decision at a time. Initial useful comparison families from the current upstream review include:

- memory budgeting, allocation leases and pager-window snapshot strategies (including Kestrel-Next);
- mip/texture residency and low-mip-first scheduling (including JustCity and AMD-XEN);
- GPU allocation attribution and format/parser optimizations (including RX580/Old Wolf);
- Linux/Proton launch and runtime adaptation (including VODKA);
- telemetry, replay, frame timing and diagnostics donors such as PengVIn.

These are candidate families, not approved winners. Re-derive thresholds and budgets for each target; do not copy donor hardware measurements, RTX/NVIDIA defaults, or unexplained tuning constants. For the Orange Pi 5 Plus + MI50/GFX906 path, record the actual RK3588/PCIe topology, MI50 PCI identity, RADV/Mesa/Vulkan and FEX/Wine/Proton/VKD3D versions, host/GPU memory budgets, and whether the measured path is native, translated, or forwarded. Compare variants on that same stack; do not rank their raw timings against Windows x64 D3D12 measurements as though they were one platform.

## Relationship to current telemetry and replay work

OpenEra already has generic frame-time, CPU, GPU-engine and thread-use statistics in `PerformanceStats`. OpenEra PR #30, which adds P50/P95/P99 and maximum frame-time reporting, is open as of 2026-12-26 and has passed its recorded exact-head CI; it is not yet merged. SixEra should consume such generic OpenEra improvements only through a later reviewed OpenEra-base synchronization after they merge, rather than assuming the feature is already in SixEra.

The SixEra parity inventory includes capture/replay, pass timing, shader-variant comparison and divergence reporting, but those capabilities are not yet a completed deterministic evaluation harness. Build the harness in stages: stable workload/replay identity, correctness oracle and divergence report first; then per-candidate measurement and environment capture; then controlled A/B execution and aggregate decision reporting. Actual-title capture and evaluation remain local under the current data policy.

## Implementation sequence

1. **Implemented:** versioned experiment/result schema v1, a synthetic metadata example, and an offline paired comparator. See [COMPARATIVE-EVALUATION-RECORD-V1.md](COMPARATIVE-EVALUATION-RECORD-V1.md). The comparator currently reports a single primary metric; multi-metric Pareto analysis remains future work.
2. Define subsystem-specific correctness oracles and fixtures for the first comparison target.
3. Ensure the current baseline and candidate variants can be selected independently without changing unrelated runtime behavior.
4. Add deterministic replay or an equivalent repeatable workload driver for that subsystem.
5. Add per-run metric capture with environment/configuration metadata; keep raw data private.
6. Extend analysis to secondary metrics, resource budgets and Pareto summaries after the first subsystem data contract is stable.
7. **Initial synthetic comparator tests implemented:** exercise a known correct speedup and ensure an incorrect fast candidate is ineligible. Full end-to-end A/B execution is not yet implemented.
8. Qualify the first real hardware workload locally, then add other platform/backend strata as their paths become available.

Do not claim that the comparative system is implemented until the schema, replay/workload control, measurement capture, analysis, and at least one end-to-end A/B qualification have all been exercised. Do not claim a candidate is fastest or most accurate without the corresponding evidence.
