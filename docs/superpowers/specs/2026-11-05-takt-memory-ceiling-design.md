# TAKT memory ceiling

Date: 2026-11-05. Status: approved by the user ("I'll leave it all to you").

## Goal

All processes TAKT starts, summed, never exceed 100 MB of private memory.
The processes are `takt.exe`, its Bus helper (`gdbus.exe`), and `takt-settings.exe` while open.

## Evidence

- A registry-key handle leak grew `takt.exe` and the Bus helper to about 835 MB each (about 147k open `Key` handles). A restart freed all of it. The opening code is not found.
- Healthy state on 2026-11-05: `takt.exe` 45.7 MB, Bus helper 8.7 MB, combined 54.4 MB, about 1,100 handles per process.
- `takt-settings.exe` (GTK4) measures 122 MB private on its own. It breaks the goal whenever it is open.
- `takt.log` is truncated on every start (`windows/win_env.cpp:84`).

## Parts

### A. Leak guard (inside `takt.exe`)

Files: `windows/leak_guard.hpp`, `windows/leak_guard.cpp`, wiring in `windows/main_engine.cpp`, `TrayWin::notify` in `windows/tray_win.{hpp,cpp}`.

1. Pure decision function. Inputs: samples for `takt.exe` and the Bus helper (handle count, private bytes), milliseconds since the last key press, and whether this process was started by the guard less than 10 minutes ago. Output: `Ok`, `Trip`, `WaitForQuiet`, `RestartNow`, or `WarnOnly`. No Win32 calls, so it is unit-testable.
2. Sampler. Own process: `GetProcessHandleCount`, `GetProcessMemoryInfo` (private bytes). Bus helper: find the `gdbus.exe` child of `takt.exe` with a process snapshot, open it with `PROCESS_QUERY_LIMITED_INFORMATION`, read the same two numbers.
3. Timer. `g_timeout_add` every 10 seconds on the GLib main loop. Never on the audio callback. A 10-second period is needed because a leak burst adds about 9 MB.
4. Thresholds (combined private bytes of `takt.exe` plus Bus helper, and per-process handles):
   - Trip: combined over 75 MB, or either process over 2,500 handles. Normal is 54 MB and 1,100 handles.
   - Restart when no key has been pressed for 3 seconds (existing press counter; no key contents).
   - Hard ceiling: combined over 90 MB restarts at once, even during typing.
   - Overrides for live testing only: `TAKT_GUARD_MAX_MB`, `TAKT_GUARD_MAX_HANDLES`.
5. Restart. Stop the engine and the control service the normal way. Kill any remaining Bus helper that is a child of this process. Start `takt.exe --guard-restarted`. Exit with code 0. The new process shows the tray balloon "TAKT restarted to free memory". For 10 minutes it returns `WarnOnly` instead of restarting, so there is no restart loop.
6. Logging. Every 30th sample (5 minutes) write one line to `takt.log` with both processes' handle count and private MB. On a trip also write a snapshot: both samples plus the first 20 open registry key names of `takt.exe`. The snapshot goes to `takt.log` and is appended to `%LOCALAPPDATA%\takt\takt-leak.log`, which survives restarts and is trimmed at 256 KB. Logs hold numbers and key paths only, never key input.

### B. Settings window

`takt-settings.exe` must stay under the combined limit. Budget: the whole set under 100 MB with the window open. A worker measures what in the 122 MB is GTK/GLib baseline and what is TAKT (pack previews, icons, tabs). It trims what TAKT controls. If the GTK floor alone makes 100 MB unreachable, the worker reports the measured floor and does not hide it; the leader then decides the next step.

### C. Root cause

Not in this spec. The leak guard's snapshot collects the evidence. A separate investigation uses `takt-leak.log` if the leak recurs.

## Testing

- Unit tests `windows/tests/leak_guard_test.cpp`: every threshold edge, quiet wait, hard ceiling, loop guard.
- Live proof (unit tests cannot prove this): start `takt.exe` with `TAKT_GUARD_MAX_HANDLES=1500`, open about 600 extra registry handles in it, and confirm: trip logged, restart after quiet, new PIDs for `takt.exe` and Bus helper, old Bus helper gone, balloon shown, snapshot in `takt-leak.log`, sound still plays.
- Final proof: sum of private bytes of all TAKT processes, measured with the settings window open, is under 100 MB.

## Limits (stated honestly)

The guard bounds the leak by the sample period plus the quiet wait. It does not remove the leak. "Never above 100 MB" is guaranteed for the leak only to within one 10-second burst, and only if the settings window is under budget.
