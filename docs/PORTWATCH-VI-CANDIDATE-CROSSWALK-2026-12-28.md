# PortWatch VI candidate crosswalk — 2026-12-28

## Scope and ranking snapshot

Reviewed against the live [PortWatch VI dashboard](https://portwatchvi.org/) and the latest visible source/release activity as of 2026-12-28. The dashboard snapshot checked at 07:37 UTC ranked:

| Rank | Project | Lab progress | RTX 4070 RT-on reference | Samples |
|---:|---|---:|---:|---:|
| 1 | PengVIn | 96.6% | 37.7 FPS | 263 |
| 2 | vodka-continued | 96.1% | 31.0 FPS | 137 |
| 3 | Suspect | 96.1% | 28.4 FPS | 64 |
| 4 | larp-more-better | 94.9% | 28.9 FPS | 245 |
| 5 | Tequila | 94.9% | 27.7 FPS | 61 |

These are tracker values from the dashboard's RTX 4070 RT-on reference, not predictions for RK3588/MI50 and not comparable to a local FEX/Proton result. Rankings do not establish source correctness or portability.

## Candidate-by-candidate decision

### 1. PengVIn

Latest reviewed performance/diagnostics commit: [`2aba0df3a036603e61fdfbdd8408781f5c2bd4c9`](https://github.com/HelaFaye/PengVin/commit/2aba0df3a036603e61fdfbdd8408781f5c2bd4c9), version 0.3.1.

The change adds structured CPU/memory sampling, performance histograms/trends, incident aggregation and event correlation (shader compilation, pipeline links, phase/settings changes, memory and I/O pressure). It also adds record/verify/present/diff support for recorded workloads.

**Decision:** Reuse the measurement and correlation ideas, not the game-facing code. SixEra's DirectStorage access collector in [PR #13](https://github.com/HelaFaye/SixEra/pull/13) covers only the storage-source path; it is not a general CPU/GPU profiler or frame replay. VIctory already has an opt-in replay facility documented in [`docs/replay.md`](https://github.com/HelaFaye/Belobug-VIctory/blob/7048b758c18635fecec685ab2fcfcc0c5d68fd41/docs/replay.md), but SixEra's native C++ replay path remains incomplete. Revisit generic replay and structured per-pass timing after native command-recording call sites and queue retirement are integrated. Keep collection explicitly configurable and default-off.

### 2. vodka-continued

Reviewed [`vodka-continued-1.1.4-beta.2`](https://git.gtahub.st/ClemEsBot1/vodka-continued/releases/tag/vodka-continued-1.1.4-beta.2) and its December 28 release notes. The experimental native renderer exposes HDR/upscaling/frame-generation and other renderer paths, but the project's published comparison reports lower frame rate and higher VRAM use than its normal renderer in the author's RTX 4070 Super test.

**Decision:** Do not port the experimental native renderer as a performance improvement. The frame-pool initialization-versus-exhaustion distinction is a potentially useful generic failure-mode idea, but the implementation also includes title-specific offsets and mappings; only public D3D12 queue/fence behavior independently demonstrated in SixEra may be implemented.

### 3. Suspect

Reviewed [`eb76851d91bfe86e76d40ff6b5d48f49f12894e4`](https://github.com/DKSus17/Suspect/commit/eb76851d91bfe86e76d40ff6b5d48f49f12894e4), version 3.0.1. Most changes concern packaging, launcher/version separation, ownership and documentation. The vibration patch includes title-build signatures and exact offsets.

**Decision:** No direct runtime port. Exclude the offset/signature-based haptics patch. A generic controller gain fix would require an independently reproduced bug and a test that does not depend on title-derived addresses.

### 4. larp-more-better

Reviewed [`8e9044a022072158ce0f7ff0b7ecd2151727cf10`](https://github.com/larp-more-better/larp-more-better/commit/8e9044a022072158ce0f7ff0b7ecd2151727cf10), version 0.9.1. The commit includes HUDless UI handling, reflection/sampler adjustments and a Bink-video SDR BT.709 matrix/test.

**Decision:** No matching Bink/video/codec path was found in the pinned VIctory source tree (340 tracked paths). Keep the color-matrix test as a future reference only if SixEra later gains a corresponding public-format video path. Do not add a dormant port.

### 5. Tequila

Reviewed [Tequila main](https://github.com/recompdev/tequila/commit/7a1051a2343a1851d849b9f87ff1dbd120bbbac4) and these focused changes:

- [Typed null SRV/UAV descriptors](https://github.com/recompdev/tequila/commit/1abb718dc56b5841dd89209b05e93ac8f00cb43e).
- [Texture eviction/recovery and memory tracking](https://github.com/recompdev/tequila/commit/0a4738602f17d629f94854e4e20ccfcf4998a5bf), with later correctness hardening in [`490f6709db4d68cae3656fc5b397668f6d70cd39`](https://github.com/recompdev/tequila/commit/490f6709db4d68cae3656fc5b397668f6d70cd39).
- [Repeatedly rewritten texture bring-again policy](https://github.com/recompdev/tequila/commit/27b9f87b2f768e587a765e8bf27a579aaa3b9555).

**Decision:** No immediate descriptor code port. SixEra's current `ConsoleDevice.cpp` passes a null resource together with the original typed SRV/UAV description to the native D3D12 `CreateShaderResourceView`/`CreateUnorderedAccessView` methods; `MadeFor(nullptr, ...)` deliberately permits the null-resource case. The Tequila helper therefore does not yet identify a missing SixEra behavior. Add a regression test only if a concrete typed-null descriptor case fails.

The texture policy concepts are more relevant, but should enter through SixEra's existing [streamed-texture lifetime RFC, PR #17](https://github.com/HelaFaye/SixEra/pull/17), after its prerequisites in [queue capture budget/completion-token PR #20](https://github.com/HelaFaye/SixEra/pull/20). VIctory already has a texture upload state machine, optional upload-ahead workers, residency-aware staging admission, and 64 KiB page tracking with 4 KiB write-part detail in `texture.rs`, `texture/ahead.rs`, `residency.rs`, `pool.rs` and `watch.rs`. Tequila's 8 ms/50 ms values or Windows PDH metrics must not be copied as constants or transplanted into Linux/MI50.

## Cross-cutting candidates outside the top five

### Darner #1257 — persistent write-combined traffic

[Darner #1257](https://git.gtahub.st/TrustNo1/Darner/pulls/1257) uses a shadow copy and writer/version accounting to avoid rewriting clean cache lines in a persistent data transfer path. Its reported traffic reduction is a project-specific Windows/NVIDIA experiment.

**Decision:** This is not the same subsystem as VIctory's descriptor dirty-slot bitmap or its kernel write-watch journal. VIctory's `watch::Tracked` tracks title-memory writes in 64 KiB pages and can refine to 4 KiB parts; it is not evidence that SixEra has an equivalent persistent write-combined upload buffer. Before implementation, identify the exact SixEra source/destination buffer, prove writer/fence ownership and write-combined semantics, then add a shadow-delta candidate behind synthetic correctness tests and local measurements. Do not treat the DescriptorDirtySet benchmark as a proxy.

### Darner #1254 — recorder/table fast paths

[Darner #1254](https://git.gtahub.st/TrustNo1/Darner/pulls/1254) improves an already-active recorder/table pipeline through precomputed ranges and lookup/call-path shortcuts.

**Decision:** SixEra has a bounded `CommandRecorder` foundation, but its integration document still records no native `ConsoleDevice.cpp` call sites converted and no end-to-end scheduler replay path. First implement the complete ordered recording boundary, owned inputs/COM references and queue-fence lifetime. Only then profile and consider fast paths; optimizing the unused recorder would produce no runtime benefit.

### Darner #1232 — per-pass timing

[Darner #1232](https://git.gtahub.st/TrustNo1/Darner/pulls/1232) provides opt-in render-pass timings.

**Decision:** Good instrumentation pattern for a later native renderer phase, not a current code port. Use structured timing records with explicit enable/disable controls and no collection overhead when disabled.

## Upstream VIctory main is ahead of the SixEra pin

A separate source-baseline check found that the SixEra gitlink is correct but stale relative to VIctory upstream: HelaFaye/Belobug-VIctory@main was `6b8344a20e40b6cbb53bdd469077f1485da80a3e` (2026-12-24 08:18 UTC), 39 commits ahead of the frozen `7048b758c18635fecec685ab2fcfcc0c5d68fd41` pin. The exact pinned source passed SixEra PR #32's source-validation matrix; the newer 39-commit range has not been qualified by that run. The private VIctory repo has no CI of its own; no matching vicerpf workflow run for `6b8344a` was visible through the connected Actions query. **Keep the SixEra pin unchanged until the delta is reviewed and validated.**

Relevant post-pin work with a real SixEra gap:

- **BCPack/BC7 decoder:** VIctory PR #23 changes BC7 dictionary-index interpretation and PR #25 fixes incremental rANS input when a lane has decoded its symbols. The updated decoder is checked against independent `bcpack-rs` (`95da8ca`) test vectors. SixEra has no BCPack decoder; this is a genuine formats/storage gap. However, the built-in `bcpack-tables.bin` is explicitly outside VIctory's license grant and SixEra's existing decisions prohibit redistributing it. The upstream handoff notes the independent `bcpack-rs` MIT/Apache tables as a possible lawful replacement, but provenance and exact table compatibility must be checked before use. SixEra PR #25 already records that a future port must start from VIctory `74afeed` or later, not the frozen pin. Do not copy the unlicensed table.
- **XMA audio decoder:** VIctory PR #22 added XMA2 decoding, including prefix-code table work and decode-path reuse; the upstream handoff reports an approximately 45% XMA microbenchmark reduction on the author's laptop, which is not an end-to-end or MI50 result. SixEra's `AudioShims.cpp` still reports that DSP commands connect but no DSP executes; there is no native XMA decoder. The decoder is a plausible separate capability port, with the FFmpeg `wmaprodec.c` LGPL-2.1-or-later lineage retained in file-level notices and a clean provenance/license review. This does not by itself make the audio DSP runtime functional.
- **f16 host probe and shader census:** VIctory added a report-only `legacyF32ToF16` probe and an analysis of where f16 rounding results propagate. SixEra already has its own RDNA2 translator implementation for nearest-even `ToH` and toward-zero `ToHZ` conversions, recorded in `PORTING-DECISIONS.md`; do not duplicate the lowering. A useful remaining item is a runtime/driver-specific validation report on the MI50 under the actual RADV/vkd3d-proton path. WARP and RADV Vega observations are not a substitute for that run.
- **Mesh-shader fallback:** VIctory `main` adds [a staged design plan](https://github.com/HelaFaye/Belobug-VIctory/blob/main/docs/mesh-fallback.md), not an implementation. It proposes mesh-as-compute output followed by a vertex-pulling draw, with separate direct/indirect stages and replay support. VIctory's handoff explicitly identifies MI50/Vega 20 GFX906 as lacking mesh-shader support; SixEra's own target plan also requires tested mesh and barycentric fallbacks. This is a more direct Orange Pi + MI50 compatibility blocker than any top-five optimization. Next work should be a native, public-contract design and an offline inventory of supported shader/output features, then synthetic/WARP equivalence tests and eventual Proton/MI50 hardware tests. Do not copy title-specific shader identifiers, pipeline metadata, or source-project offsets.
- **Validation status:** VIctory's current handoff states that the post-pin format and shader changes have not been seen in-game; the mesh fallback is still design-only. Source-level synthetic comparisons and laptop microbenchmarks must not be upgraded into actual-title or target-hardware qualification.

The 39-commit delta therefore contains two concrete SixEra capability candidates (BCPack with a lawful table source, and XMA with preserved LGPL lineage), a f16 verification opportunity but no obvious duplicate code port, and a critical GFX906 mesh-fallback design gap. None warrants an automatic submodule bump or a direct OpenEra transplant. OpenEra must still satisfy its own contribution rules independently.
## Current implementation and CI status

- SixEra `main` was `1d8d58809c5946de43d99e9c2d374947064f3165` at review. The history-preserving import PR [#1](https://github.com/HelaFaye/SixEra/pull/1) is merged; it did not complete native VIctory feature parity.
- The VIctory submodule gitlink is exactly `7048b758c18635fecec685ab2fcfcc0c5d68fd41`; the old `.gitmodules` URL redirects to canonical `HelaFaye/Belobug-VIctory`. This is a consistent, intentionally fixed pin, **not the latest VIctory source**: upstream `main` is `6b8344a20e40b6cbb53bdd469077f1485da80a3e`, 39 commits ahead as of 2026-12-28. See the next section; do not advance the pin without a separate source/license/test review.
- Descriptor dirty-set oracle [PR #28](https://github.com/HelaFaye/SixEra/pull/28) head `c67d24747b225f543f60ced003ccc4d3b3ead22f` passed all four jobs in [run #52084817335](https://github.com/HelaFaye/SixEra/actions/runs/52084817335). It remains draft and stacked on descriptor integration work.
- Descriptor benchmark [PR #29](https://github.com/HelaFaye/SixEra/pull/29) is stacked on #28. Its portable workflow [#52253380738](https://github.com/HelaFaye/SixEra/actions/runs/52253380738) passed both Linux/FEX and Windows/Proton build/smoke jobs and published [Linux artifact 18032722766](https://github.com/HelaFaye/SixEra/actions/runs/52253380738/artifacts/18032722766) and [Windows artifact 18031698547](https://github.com/HelaFaye/SixEra/actions/runs/52253380738/artifacts/18031698547). The follow-up PR checks for the doc-updated head were running when this note was prepared. These are correctness/build checks only; no local timing data or winning candidate exists.
- Current-source validation [PR #32](https://github.com/HelaFaye/SixEra/pull/32) successfully validated the pinned VIctory revision and the depth-bias feature matrix. The Wave32 candidate matrix failed four shader-emission tests on the hosted WARP software adapter because it could not create the required SM 6.6 compute pipeline. This is an unresolved environment/test qualification failure, not a demonstrated Wave32 runtime regression. Do not mark that candidate qualified.
- OpenEra percentile UI [PR #30](https://github.com/HelaFaye/OpenEra/pull/30) passed its four CI gates in [run #51039611776](https://github.com/HelaFaye/OpenEra/actions/runs/51039611776), but remains open. SixEra should consume it only after merge and a later OpenEra-base synchronization, with OpenEra's clean-room rules preserved.

## Branch reconciliation blocker

The former integration branch `integration/victory-full-port-20261219` is now 11 commits behind SixEra `main` and has zero unique commits; PR #1 already brought its history into `main`. PRs #13, #17 and legacy #20 still target that old base; PR #34 is the fresh current-main queue-budget replacement:

| PR | Unique branch commits vs current `main` | Commits behind `main` | Current mergeability |
|---|---:|---:|---|
| [#13 DirectStorage telemetry](https://github.com/HelaFaye/SixEra/pull/13) | 158 | 300 | Dirty |
| [#20 queue budget/completion tokens — legacy draft](https://github.com/HelaFaye/SixEra/pull/20) | 36 | 35 | Dirty |
| [#34 current-main queue budget/completion refresh](https://github.com/HelaFaye/SixEra/pull/34) | 8 commits in fresh branch; base is current main | 0 | Open draft; exact-head CI #52256145534 running |
| [#17 streamed-texture lifetime RFC](https://github.com/HelaFaye/SixEra/pull/17) | 7 | 35 | Dirty |

The historical exact-head CI runs for #13, #20 and #17 passed (#50921560964, #51054740385 and #51042001513 respectively), but predate current main. PR #34 is a fresh current-main reapplication of #20's queue budget/completion-token feature; it leaves the original #20 draft untouched. PR #34 is not yet qualified until its exact-head CI and review pass. After #34 is reviewed and merged, refresh #17 on top of the resulting current main. Reconcile #13 separately because its storage/shim/reporting changes overlap later main work. Keep all drafts until refreshed exact-head CI and review pass.

## Recommended execution order

1. Keep the private VIctory source pin fixed and preserve provenance; do not move title-derived offsets, signatures, memory layouts or game assets into SixEra/OpenEra.
2. Review and qualify fresh current-main PR #34 for queue-retirement safety and bounded accounting; leave legacy PR #20 untouched.
3. After #34 is reviewed and merged, refresh PR #17 on top of the reviewed queue contract, then implement the pure texture generation/coverage state machine and synthetic tests before D3D12 resource publication.
4. Refresh PR #13 independently; preserve its `diagnostics.access_stats=false` default and its exact/approximate/unattributed provenance distinctions. Do not fold it into texture runtime work.
5. Finish the descriptor PR #5 → #28 → #29 dependency chain against current main. Keep the atomic baseline in production until a separately reviewed, correctness-qualified local comparison justifies a change.
6. Integrate native command-recording call sites as an ordered boundary before applying Darner-style recorder fast paths or render-pass profiling.
7. Add generic replay/per-pass telemetry only after those lifetimes are proven; collection must remain opt-in/default-off with a disable control.
8. Keep OpenEra work separate. Only independently compliant, generic changes may enter OpenEra; no VIctory title-specific source-derived behavior is eligible.

No VIctory, SixEra runtime or OpenEra runtime code was changed by this review. The only implementation change in this work session is the separate PR #29 workflow correction that now publishes the Linux artifact from the Linux job.
