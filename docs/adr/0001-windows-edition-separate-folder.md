# Separate Folder for Windows Edition

**Status:** Accepted — 2026-10-06

## Context

TAKT was originally written for Linux (CachyOS/Arch). We want to create a Windows edition that achieves full feature parity (providing the exact same set of features) on Windows 10. At the same time, the existing Linux edition must remain frozen (completely untouched and stable) so that development of the Windows edition cannot break or destabilize existing Linux functionality.

## Decision

Place all Windows-specific code in a dedicated top-level `windows/` folder while keeping the existing Linux codebase frozen. The Windows build compiles shared portable code from `src/` unchanged, using a shim header (a lightweight compatibility header that supplies Linux input event definitions on Windows) located at `windows/compat/linux/input-event-codes.h`. Files that require platform-specific changes are copied and adapted inside `windows/`.

## Consequences

- Good: The existing Linux edition remains frozen and protected against regressions (bugs introduced into previously working features).
- Good: Core audio mixing and configuration parsing logic in `src/` is reused directly without code divergence.
- Bad: Files that require platform adjustments must be adapted inside `windows/`, so future non-portable fixes will not automatically sync between platforms.

## Rejected alternatives

- In-place cross-platform adapters in `src/` (the approach in document 023): Rejected because modifying shared Linux files directly risks introducing bugs into the frozen Linux edition.
- Full independent copy of all source code: Rejected because duplicating portable audio and configuration algorithms creates unnecessary maintenance overhead.
