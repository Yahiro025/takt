# Step 027 — Settings tone-pad refinement

## Goal and approved design

Refine the existing Sound-tab Warm / Bright / Thock / Clack control in the Keeby-inspired direction approved by the user: usability improvements, unchanged 176×176 pad and dark palette. Native readable labels sit above and below the pad, aligned left/right; remove the internal tiny labels and crosshair. Keep a quiet symmetric dot lattice, a white circular handle with a subtle edge, and full tone range without clipping. Add keyboard adjustment and visible focus. Volume implementation, stereo width, profiles, engine, and DSP remain unchanged.

## What was built

- `src/ui/settings_logic.hpp`: shared 14-pixel inset for forward/inverse tone geometry. Pointer overshoot clamps; unusable dimensions return neutral/safe panel center. Existing x left−1/right+1 and y top+1/bottom−1 semantics are preserved.
- `src/ui/sound_controls.cpp/.hpp`: the returned control is a root-owned wrapper containing native external labels and the 176×176 drawing area. State stores the drawing area, replacing the separate heap-allocated widget/state pair. Rendering and pointer input share the same geometry helpers. The handle is 18 pixels across including its edge.
- Primary click/drag, double-click neutral, immediate keyboard changes, throttled drag updates, and final release/cancellation flush are supported. Arrow step is 0.05, Shift+arrow is 0.01, and Home resets to neutral. Accessible name/instructions are supplied; screen-reader output was not evaluated.
- Double-click sequence state prevents a competing drag callback from overwriting neutral. Inactive/cancelled drag callbacks do not remap an invalid start point; cancellation retains and flushes the last selected tone.
- `src/ui/app.cpp`: scoped blue focus outline. `src/ui/tabs.cpp`: top-align the tone wrapper and existing volume wrapper. Caption and control-top alignment is maintained with the same six-pixel grouping gap.
- `tests/settings_logic_test.cpp`: meaningful four-corner containment/full-range regression, clamping round-trip coverage, and degenerate usable-dimension behavior. No new dependency, CMake target, configuration, audio behavior, or global design system.

## Verification — 2026-10-08

### Build and regression

Windows UCRT64 Release build in `build/win-tone` succeeded. Full CTest suite: **8/8 passed**. The containment regression failed before implementation at the handle-bound assertion, then passed after the inset mapping. The old outer-edge pixel expectation was replaced with consumer-visible containment and round-trip checks.

The first `build/win-rel` link was blocked because the user's running `build/win-rel/takt-settings.exe` locks that output on Windows. No user process was stopped. A separate development build directory avoids the lock. The fresh build reports existing unrelated `SW_MAX` redefinition and wide-path `%s` warnings; neither was changed.

### Actual native settings surface

A throwaway harness used the real `build_window` and current settings objects under a distinct application ID, against the existing fake Control1 service at `org.takt.ToneSmokeTest`. Native Win32 pointer/key events were targeted only to the harness window. The user's running settings/engine were not replaced. Queried fake-engine state demonstrated:

| Scenario | Observed tone |
| --- | --- |
| Right arrow from (−0.4, 0.3) | (−0.35, 0.3) |
| GTK key signal with Shift modifier from (−0.35, 0.3) | (−0.36, 0.3) |
| Native Home | (0, 0) |
| Native top-left click | (−1, +1) |
| Native top-right click | (+1, +1) |
| Native bottom-left click | (−1, −1) |
| Native bottom-right click | (+1, −1) |
| Native off-center double-click | (0, 0) |
| Subsequent real drag beyond bottom/right edges | (+1, −1) |
| Hide/unmap cancellation after selecting center + 24px horizontally | Last tone retained: approximately (0.3243, 0) |

Cancellation cleared dragging. Volume remained exactly 1.0 before/after tone interactions. Native window content was 450×560; drawing pad 176×176; actual native scale 1.

Two real gesture failures were exposed and corrected before completion: recognized double-click initially ended at the clicked tone because drag callbacks overwrote neutral; cancellation initially used a now-invalid drag start and jumped to the wrong corner. The final harness passed both scenarios after their root fixes.

### Visual evidence and review

One batched native visual inspection covered neutral, focus, and all four extremes; a final confirming inspection covered focus and the bottom-right extreme. Labels are readable, external and aligned; crosshair is absent; dots are restrained and symmetric; the entire handle is visible at every corner; the focused pad has a clear outline. No visual polishing loop or new visual identity was introduced.

Window/root-only GTK snapshots and the qualified interaction log remain in gitignored `build/smoke/tone-100-{neutral,focused,top-left,top-right,bottom-left,bottom-right}.png` and `build/smoke/tone-verification.log`. Temporary harness sources/executables were removed after verification.

The UI and checks workers used the requested **GPT-6 Luna, effort Max** through the official Command Code CLI. OMP's API route was denied by the Go plan; the official CLI executed the requested model. Headless file writes were denied, so workers authored patches and the parent applied them through authorized repository tools to isolated copies, then the backed-up real tree. No permission bypass, model substitution, credential change, or real-repository commit occurred. Final independent Luna review found no important correctness or scope issues.

## Limits and running the build

- **Physical Shift+arrow remains unverified.** Windows reported the injected Shift as held, but the resulting GTK arrow event had no Shift modifier. The fine-step handler was exercised through the live GTK key signal with `GDK_SHIFT_MASK` and produced the correct engine tone. This does not prove physical/native Shift propagation; no platform-specific workaround was added to production code.
- Visual verification covers this Windows desktop at **100% native scale only**. Other display scales, screen readers, Linux runtime/sanitizers, installed packaging, and live audio/listening were not evaluated. Engine/RT code is untouched.
- Close the current Settings window yourself before opening the new build, so GtkApplication uniqueness does not present the older window. From MSYS2 UCRT64 at the repository root: `./build/win-tone/takt-settings.exe`. The existing engine can remain running.
- Rebuild/check this directory with `cmake --build build/win-tone && ctest --test-dir build/win-tone --output-on-failure` in the UCRT64 environment. `build/win-rel` can be relinked once its Settings process has exited.
