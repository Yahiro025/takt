# In-Process Raw Input for Keystroke Capture

**Status:** Accepted — 2026-10-06

## Context

On Linux, TAKT reads keyboard events through a separate privileged background helper (`takt-inputd`) because accessing raw input devices (`/dev/input`) requires elevated operating system permissions. On Windows, we need to capture global keyboard presses and mouse clicks while keeping the architecture minimal and secure.

## Decision

Capture keyboard and mouse events directly inside the TAKT engine process using the Win32 Raw Input API with the `RIDEV_INPUTSINK` flag (a mode that allows a background window to receive input messages even when out of focus). There is no privileged helper on Windows; typing in admin windows may be silent; TAKT never asks for admin (administrator privileges).

## Consequences

- Good: Avoids the architectural complexity, IPC overhead, and security risks of running a separate privileged helper daemon on Windows.
- Good: Raw Input is an asynchronous operating system API that does not introduce typing delay or input lag into active applications.
- Bad: Because standard Windows programs cannot intercept input directed to elevated processes, typing in admin windows may be silent.

## Rejected alternatives

- Low-level Windows keyboard hooks (`WH_KEYBOARD_LL`): Rejected because global hooks execute synchronously on the input thread and can cause noticeable system typing lag.
- Custom kernel-mode input drivers: Rejected because writing, signing, and deploying drivers introduces excessive complexity and system crash risks.
- Requiring administrator elevation for TAKT: Rejected because TAKT must run safely with standard user privileges and never prompt for administrator access.
