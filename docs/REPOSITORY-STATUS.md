# SixEra repository code status

Last verified: 2026-12-28

## Product and source boundaries

SixEra is the GTA VI-focused native C++ implementation on the OpenEra C++20 / Windows x64 / D3D12 foundation. OpenEra remains the separate general GameCore project. The native SixEra port is incomplete; no GTA VI boot, visual correctness, frame rate, RK3588/MI50 qualification, or title compatibility claim is made.

The private `vendor/VIctory` submodule is an immutable reference pinned to `HelaFaye/Belobug-VIctory@7048b758c18635fecec685ab2fcfcc0c5d68fd41`. Its gitlink matches the documented pin, and the legacy `.gitmodules` URL redirects to the canonical repository. However, current upstream VIctory `main` is `6b8344a20e40b6cbb53bdd469077f1485da80a3e`, 39 commits ahead. The frozen pin is internally consistent but not current upstream. Do not bump automatically: review the post-pin BCPack/BC7, XMA, f16-probe/census and mesh-fallback work separately. The unlicensed BCPack table remains excluded; mesh fallback is design-only but a priority MI50 GFX906 compatibility gap.

Source admissibility, provenance, compatible-license notices, and the ban on game-derived content in Git/hosted CI remain hard gates. See [PORTWATCH-VI-CANDIDATE-CROSSWALK-2026-12-28.md](PORTWATCH-VI-CANDIDATE-CROSSWALK-2026-12-28.md) for the current candidate-by-candidate decision. No PortWatch top-five implementation has been blindly transplanted.

## Default-branch baseline

Current `main` at review: `1d8d58809c5946de43d99e9c2d374947064f3165`.

The history-preserving import [PR #1](https://github.com/HelaFaye/SixEra/pull/1) is merged. The current main tree contains the imported native foundation, descriptor/queue lifetime base and translator work. An open PR, green CI on an old base, or a successful synthetic test does not mean its work is already in main.

## Current upstream-source review

The pinned VIctory revision was validated in PR #32, but current upstream is 39 commits ahead. The separate review in [PORTWATCH-VI-CANDIDATE-CROSSWALK-2026-12-28.md](PORTWATCH-VI-CANDIDATE-CROSSWALK-2026-12-28.md) identifies BCPack/BC7 and XMA capability gaps, an already-covered f16 lowering, and a GFX906 mesh-fallback blocker. The pin remains unchanged until that delta is reviewed and checked. SixEra PR #25 already records the BCPack table-license exclusion and required source floor. Current SixEra code has a mesh pipeline-stream adapter and DispatchMesh forwarder, but its native translator handles only Vertex/Pixel/Compute; there is no MeshShaderTier capability query or compute/classic-graphics fallback. The public-API design is in draft PR #36.

## Current evaluation and source-validation PRs

| PR | Scope | Current exact evidence | State and merge gate |
|---|---|---|---|
| [#26](https://github.com/HelaFaye/SixEra/pull/26) | Comparative correctness/performance protocol | [#52072933060](https://github.com/HelaFaye/SixEra/actions/runs/52072933060) passed on its recorded head | Open draft; verify base/head before integrating |
| [#27](https://github.com/HelaFaye/SixEra/pull/27) | Versioned experiment schema and offline comparator | [#52073881293](https://github.com/HelaFaye/SixEra/actions/runs/52073881293) passed on its recorded head | Open draft; stacked on #26 |
| [#28](https://github.com/HelaFaye/SixEra/pull/28) | Independent DescriptorDirtySet correctness oracle and concurrent-drain test | [#52084817335](https://github.com/HelaFaye/SixEra/actions/runs/52084817335) passed all four required jobs on `c67d24747b225f543f60ced003ccc4d3b3ead22f` | Open draft; stacked on descriptor integration; its base is substantially behind current main |
| [#29](https://github.com/HelaFaye/SixEra/pull/29) | Test-only candidate adapters and local DescriptorDirtySet microbenchmark | Exact-head CI [#52253820726](https://github.com/HelaFaye/SixEra/actions/runs/52253820726) passed all four C++/docs gates; portable run [#52253820728](https://github.com/HelaFaye/SixEra/actions/runs/52253820728) passed Linux/FEX and Windows/Proton build/smoke and published both executables | Open draft, stacked on #28; all six checks green. No local paired timings or candidate winner yet |
| [#32](https://github.com/HelaFaye/SixEra/pull/32) | CI validation of pinned VIctory and selected feature variants | Main CI [#52193421462](https://github.com/HelaFaye/SixEra/actions/runs/52193421462) passed. Pinned-source validation [#52193421503](https://github.com/HelaFaye/SixEra/actions/runs/52193421503) passed the current pin and depth-bias matrix; Wave32 variant failed four SM 6.6 compute-pipeline tests on hosted WARP | Open draft; do not qualify Wave32 from this run |

PR #29's portable benchmark only checks CPU data structures with synthetic slot IDs. It does not measure the GPU, real descriptor mirror, queue/fence lifetimes, GTA VI or RK3588/MI50. Use the hosted artifacts through the documented FEX/Proton runners only for a local paired comparison; preserve the atomic implementation as production baseline until source review, correctness and timing uncertainty gates all pass.

PR #34 has all four exact-head gates green and is ready for review, but remains unmerged with no review submission. PR #35 is a documentation-only texture-lifetime RFC stacked on #34 and has all four exact-head checks green. PR #36 is a separate current-main mesh-fallback design with documentation-only scope.

## Other active feature work: stale-base reconciliation required

The former `integration/victory-full-port-20261219` branch is 11 commits behind current `main` and has zero unique commits; its content has been included through merged PR #1. Legacy PRs #13, #17 and #20 still target that former base. PR #34 is the fresh current-main queue replacement; #35 is stacked on #34; #36 is an independent current-main design:

| PR | Scope | Unique commits vs current main | Behind current main | Historical exact-head CI |
|---|---|---:|---:|---|
| [#13](https://github.com/HelaFaye/SixEra/pull/13) | DirectStorage access telemetry | 158 | 300 | [#50921560964](https://github.com/HelaFaye/SixEra/actions/runs/50921560964) passed |
| [#20](https://github.com/HelaFaye/SixEra/pull/20) | Legacy queue capture budget and completion tokens draft | 36 | 35 | [#51054740385](https://github.com/HelaFaye/SixEra/actions/runs/51054740385) passed on stale base |
| [#34](https://github.com/HelaFaye/SixEra/pull/34) | Fresh current-main queue budget/completion-token refresh | 8 commits from current main | 0 | [#52256145534](https://github.com/HelaFaye/SixEra/actions/runs/52256145534) passed all four gates; ready for review |
| [#17](https://github.com/HelaFaye/SixEra/pull/17) | Legacy streamed-texture lifetime RFC (design-only) | 7 | 35 | [#51042001513](https://github.com/HelaFaye/SixEra/actions/runs/51042001513) passed on stale base |
| [#35](https://github.com/HelaFaye/SixEra/pull/35) | Current-main streamed-texture lifetime RFC | Stacked on #34 | 0 from dependency head | [#52257767756](https://github.com/HelaFaye/SixEra/actions/runs/52257767756) passed all four gates; open draft |
| [#36](https://github.com/HelaFaye/SixEra/pull/36) | GFX906 mesh-shader fallback design | 2 commits from current main | 0 | [#52258791391](https://github.com/HelaFaye/SixEra/actions/runs/52258791391) passed all four gates; open draft pending design review |

Those checks are historical and do not qualify the branches against current main. Review fresh current-main PR #34 first; it reapplies the queue budget/completion-token contract without modifying legacy PR #20. After #34 is reviewed and merged, refresh #17 against the resulting current main. Reconcile #13 separately. Keep all three drafts until refreshed exact-head CI and review pass. Do not retarget or force-push them blindly.

## OpenEra boundary

[OpenEra PR #30](https://github.com/HelaFaye/OpenEra/pull/30) adds generic frame-time P50/P95/P99 and maximum reporting. Its exact-head CI [#51039611776](https://github.com/HelaFaye/OpenEra/actions/runs/51039611776) passed all four gates; the PR remains open. SixEra may consume it only after merge and a later OpenEra-base synchronization. OpenEra's original `CONTRIBUTING.md` remains authoritative: VIctory title-specific source-derived behavior is not eligible for OpenEra.

## Execution order

1. Review and qualify the fresh current-main PR #34 for queue budget, completion tokens, ordered pre-submit validation and uncertainty quarantine; keep legacy PR #20 untouched.
2. After #34 merges, refresh PR #17 on top of the reviewed queue/completion contract; implement pure texture generation/coverage tests before native D3D12 resource publication.
3. Refresh PR #13 independently, preserving `diagnostics.access_stats=false` and explicit exact/source-span/address-only provenance.
4. Refresh descriptor integration → #28 → #29 against current main, then collect paired local FEX or Proton timings. Do not replace the atomic baseline from CI smoke results.
5. Integrate native command-recording call sites as one ordered boundary before considering recorder fast paths, replay or per-pass timings.
6. Keep telemetry structured and opt-in/default-off with a disable control. Keep OpenEra and SixEra code/provenance boundaries separate.

The PortWatch crosswalk records why no direct top-five feature transplant is currently justified. The only runtime-adjacent change in this review session was a narrow correction to PR #29's portable artifact-upload workflow; no VIctory, SixEra or OpenEra runtime implementation was changed.
