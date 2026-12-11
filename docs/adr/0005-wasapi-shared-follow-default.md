# WASAPI Shared Mode Audio Following Default Device

**Status:** Accepted — 2026-10-06

## Context

TAKT requires low-latency audio output to trigger switch sounds instantly as the user types. On Linux, PipeWire handles real-time audio playback. On Windows, the standard modern low-level audio framework is WASAPI (Windows Audio Session API).

## Decision

Implement the Windows audio engine using WASAPI in event-driven shared mode, configured to automatically follow Windows default-output switches (redirecting audio when the user plugs in headphones or changes the default playback device).

## Consequences

- Good: Shared mode lets TAKT play typing sounds concurrently with other system audio (such as music, media, or games) without monopolizing the audio device.
- Good: Event-driven notification provides responsive playback with low latency, and endpoint change listeners handle hardware switches smoothly.
- Bad: Latency is limited by the Windows shared mixing buffer period (approximately 10 milliseconds), which is slightly higher than exclusive hardware mode.

## Rejected alternatives

- WASAPI exclusive mode: Rejected because exclusive mode locks the sound device exclusively for TAKT, blocking all other applications on the system from producing audio.
- Third-party audio libraries (such as PortAudio, SDL, or miniaudio): Rejected because using the native WASAPI platform API avoids adding third-party dependencies when the operating system already provides the required functionality.
