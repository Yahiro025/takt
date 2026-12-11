# D-Bus via GLib on Windows for Control IPC

**Status:** Accepted — 2026-10-06

## Context

TAKT uses IPC (inter-process communication, how two separate programs talk to each other) so that the command-line interface (`takt ctl`) and the Settings window can query and update the background engine. On Linux, this communication uses the `org.takt.Control1` interface over D-Bus (a message bus system). We need an IPC mechanism on Windows that preserves this control protocol.

## Decision

Implement the `org.takt.Control1` control service on Windows using D-Bus provided by GLib/GIO. It uses a localhost-only bus (a local communication bus that does not accept remote network connections); it carries settings, never keystrokes; this is acceptable for a single-user PC.

## Consequences

- Good: Reuses the existing D-Bus interface definition, method names, signals, and client logic from the Linux edition without redesigning the protocol.
- Good: Keeps keystrokes completely isolated from the control channel, maintaining user privacy.
- Bad: Running D-Bus on Windows relies on GLib's session bus autolaunch mechanism or a background daemon helper rather than native Windows operating system primitives.

## Rejected alternatives

- Windows named pipes with custom Logon-SID access controls: Rejected because designing and securing a custom pipe protocol requires rewriting existing client and server control layers that already work reliably over D-Bus.
