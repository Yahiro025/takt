# Step 026 — Settings volume-control refinement

## Goal and agreed design

Refine the existing Sound-tab volume control, not the whole settings window. Keep the dark/white vertical pill and adjacent tone pad. Center “Volume” above the pill; keep a separate mute button inside its bottom cap. Show an exact percentage only on volume hover, focus, or drag. Muting preserves the chosen volume; adjusting volume resumes sound. The tone pad, stereo-width control, profile list, and engine/audio implementation remain unchanged.

## What was built

- `src/ui/sound_controls.cpp/.hpp`: a GTK label above the existing Cairo pill background; a native vertical `GtkScale` for keyboard/accessibility semantics; a separate `GtkToggleButton` in the bottom 44 logical pixels. Native symbolic speaker icons replace the hand-drawn glyph.
- A capture-phase drag gesture maps only the upper slider region to 0–100%. The first and last draggable pixels reach the exact endpoints. Dragging beyond that region clamps volume without activating mute, and release/cancellation flushes the final throttled value.
- A nonmodal percentage popover sits to the left, clear of the tone pad. It updates on hover, keyboard focus, and dragging without moving the caption or surrounding controls.
- Mute uses the existing `SetEnabled` API, never sets volume to zero. Pointer and keyboard volume adjustment resume sound, including adjustment at an already-reached boundary.
- `src/ui/app.cpp`: scoped volume CSS and state synchronization for both volume and sound-enabled state. Engine refreshes do not overwrite an in-progress drag or emit user commands. The old volume-only setter/drag-query interface was removed and its caller migrated.
- `src/ui/tabs.cpp`: bottom-align the unchanged tone pad with the pill beneath its new external caption.
- `tests/sound_controls_test.cpp`: regression coverage for mute/restore preserving volume, remote-state synchronization while muted, keyboard unmute, boundary adjustment, and the extreme draggable pixels. Registered in Linux and Windows CMake; skips with exit 77 when GTK cannot initialize a display.

## Verification — 2026-10-08

Windows UCRT64 Release build succeeded. Full Windows CTest suite: **8/8 passed**, including `sound_controls_test`.

The new regression initially failed because the original drawing-only control had no native slider or independent mute button. A second boundary assertion failed with `y / height`, then passed after mapping the last reachable pixel with `y / (height - 1)`.

A throwaway harness launched the actual settings window under a distinct application ID and the existing fake Control1 service under `org.takt.VolumeSmokeTest`; no installed engine/settings instance was stopped or replaced. Native pointer/key events and queried engine state demonstrated:

| Interaction | Observed engine state |
| --- | --- |
| Initial level | Enabled, 65% |
| Click mute | Disabled, still 65% |
| Up-arrow adjustment | Enabled, 66% |
| Click first draggable pixel | Enabled, exactly 100% |
| Click last draggable pixel | Enabled, exactly 0% |
| Mute, then Down at zero | Enabled again, still 0% |
| Real mouse drag from midpoint across mute cap | Enabled, final volume 0%; mute button not activated |

A scoped inline visual review checked valid window-only captures of idle, hover (65%), muted, keyboard focus (66%), full (100%), and empty (0%) states. Label and native speaker are centered; percentage feedback remains outside the changing fill; slider and mute have distinct visible focus outlines. Valid evidence remains in `build/smoke/volume-100-{idle,hover,muted,keyboard,full,empty}.png` (gitignored). Invalid capture evidence was discarded and replaced. The throwaway harness was removed after verification.

The incumbent palette, system typography, and compact control arrangement were preserved. No new visual identity or global design system was introduced; pre-existing absent PRODUCT.md/DESIGN.md and unrelated documentation drift were not repaired. Finish review/documentation ran inline because the specialized Impeccable finish roles are not exposed in this harness.

## Limits and running the build

- Visual verification is at this desktop's native **100% scale only**. Other Windows display scales, screen-reader output, and Linux runtime/sanitizer checks were not exercised. `GDK_SCALE=2` was ignored by the Win32 backend and is not evidence for 200% scaling.
- No package was rebuilt, installed binaries were not updated, and live audio/listening was not evaluated. Engine/RT code is untouched.
- The initial full rebuild reported an existing wide-path `fprintf("%s", path.c_str())` warning in `src/sound_pack.cpp`; this unrelated warning was not changed.
- Close the currently running installed Settings window before opening `./build/win-rel/takt-settings.exe` from MSYS2 UCRT64. Otherwise GtkApplication uniqueness can bring the old installed window forward instead of showing the development build. The installed engine can remain running.
- On Linux, include `sound_controls` with the GTK-based exclusions for a TSAN run: `ctest --test-dir build/integ-tsan -E 'dbus_menu|control_service|kbus_client|visualizer_backdrop|sound_controls'`. The new GUI test requires an available GTK display to run rather than skip.
