# SixEra porting progress

Last updated: 2026-12-19

## State at handoff
- SixEra was an empty public repository at the start.
- A bootstrap receipt is committed. The OpenEra source import is being staged as a history-preserving integration branch/PR; until merged, SixEra main is not yet the full OpenEra fork.
- AGENTS, asset policy, port matrix, plan, progress and handoff are established before runtime changes.
- No Belobug runtime code has yet been ported or wired into the target runtime.
- No game files, captures, shader dumps or memory dumps were imported.
- No GTA VI boot, rendering, ray-tracing, performance or playability result is claimed.

## Pinned sources
| Source | Revision | Status |
|---|---|---|
| OpenEra | 4512c123b1c4330e91daa361ebd2cc5c04b63573 | Intended source baseline |
| Belobug handoff | 8f27949d74de1da2caf8aa597fdcd328b85ea906 | Read as reference; eligible work classified |
| OpenEra PR #22 | e8bfac353779d4bb6e95e1916d9599f379332912 | Not imported; aggregate draft candidate |
| OpenEra PR #23 | 94e48a0d2f6069d0a3ca714c72f24d60de7393de | Not imported; draft profile/save work |
| OpenEra PR #24 | ec02362ab7ad21146ff866202d77c284ac6db488 | Not imported; draft DirectStorage work |

Refs are an audit snapshot. Verify current PR heads and CI before syncing.

## Verification
- Repository metadata and source reads: complete.
- OpenEra CONTRIBUTING and compatibility status: inspected.
- Belobug AGENTS, architecture, findings, replay, ray-tracing and asset-policy docs: inspected.
- Source ancestry and SixEra CI: pending import branch/PR.
- Windows build, runtime, title boot and physical GPU behavior: unverified.

## Next
1. Verify import PR ancestry and inherited CI.
2. Review OpenEra PR #22/#23/#24 before syncing.
3. Add synthetic-only metrics and replay.
4. Port one small scheduling/coherence feature with tests and attribution.
5. Keep title-specific BVH structures and all game-derived data excluded.
