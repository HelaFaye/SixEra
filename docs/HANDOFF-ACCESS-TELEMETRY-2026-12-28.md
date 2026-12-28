# DirectStorage access telemetry — implementation handoff (2026-12-28)

## Objective

Add opt-in, run-scoped DirectStorage source-access telemetry to SixEra's existing native C++ runtime. The collector is diagnostic only: it does not change request scheduling, storage layout, asset loading policy, repacking, or prefetch behavior.

## Branch and provenance

- Consumer: `HelaFaye/SixEra`.
- Successor branch: `feat/directstorage-access-telemetry-current-main-20261228`, created from current `main` at `1d8d58809c5946de43d99e9c2d374947064f3165`.
- Historical SixEra PR #13 is preserved unchanged. It remains draft and stacked on the old integration branch; its 158-commit branch was not retargeted or merged.
- OpenEra PR #26 contains related generic telemetry but remains open/draft. This SixEra change is reviewed independently against current `AGENTS.md`, the inherited OpenEra `CONTRIBUTING.md`, and public platform contracts. No OpenEra merge or backport is implied.
- VIctory submodule pin remains `7048b758c18635fecec685ab2fcfcc0c5d68fd41`; no VIctory runtime code, game content, title offsets, signatures, interface layouts, or source pin changes are part of this work.

## Runtime behavior

- `diagnostics.access_stats` defaults to `false`; opt-in is per run.
- File-backed DirectStorage reads record title-relative UTF-8 source path, source offset, successfully read bytes, request count, and time spent in the source operation.
- Explicit memory-source reads record request, byte, and source-copy duration. Tracked origins map them to file offsets only where the copy is one-to-one; transformed data remains `source_span`, and unknown origin remains `address_only`.
- `access.txt` presents the top 128 request-ranked ranges. Versioned `access.json` includes every stored range, provenance, completeness and dropped-event data; it redacts process addresses.
- The collector does not observe arbitrary CPU loads/stores, GPU shader memory reads, ordinary Win32/C-runtime file reads, cache hits/misses, or physical-device I/O latency.
- Real reports stay in the per-title local report directory. CI contains synthetic fixture paths and counters only.

## Shutdown contract

Each enabled DirectStorage request takes a shared operation lease spanning source I/O/copy, timing, and memory-origin publication. The disabled path does one atomic admission check and takes no operation lock or clock sample.

Shutdown closes admission to new operations, waits for admitted requests to finish recording, then disables the collector and writes the frozen final report. This prevents a request admitted before shutdown from being silently omitted because it had not yet reached its recorder call.

## Memory-origin invalidation

Successful `VirtualFree` release/decommit and physical-page remapping invalidate overlapping origin records. Full-allocation invalidation obtains the allocation extent before the free and includes interior origin entries. The invalidation path itself takes an operation lease only when collection is enabled.

## Validation and remaining gates

- Historical PR #13 checks do not qualify this successor. The new branch needs exact-head MSVC + C++ Core Check, Clang-CL, clang-format/clang-tidy, and compatibility-doc jobs.
- Review the active-operation drain regression alongside synthetic aggregation, provenance, JSON escaping/redaction, report-freeze, and interior-allocation invalidation tests.
- Inspect the complete branch diff for current-main preservation, default-off behavior, source provenance, and absence of game-derived content before opening the draft PR.
- No real-title profile, D3D12 device run, Orange Pi / MI50 qualification, performance result, automatic repack, or prefetch is claimed.
