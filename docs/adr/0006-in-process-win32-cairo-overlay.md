# In-Process Win32 Layered Window and Cairo for Visualizer Overlay

**Status:** Accepted — 2026-10-06

## Context

The visualizer is an on-screen keyboard overlay that displays key presses, animations, and ripple effects. On Linux, it runs as a separate GTK4 process using `gtk4-layer-shell` to render transparent overlays on Wayland compositors. Windows does not support Wayland layer shell protocols, requiring a native Windows approach for top-level transparent overlays.

## Decision

Implement the visualizer overlay as a Win32 layered window running directly on a dedicated rendering thread inside the TAKT engine process. Graphics and key animations are drawn using Cairo (the 2D vector graphics library used in the Linux visualizer) into a memory bitmap buffer, and rendered to the screen with `UpdateLayeredWindow`.

## Consequences

- Good: Directly reuses the existing Cairo drawing routines and spring animation math from `src/visualizer/viz_app.cpp`, ensuring visual parity between platforms.
- Good: Running in-process on a dedicated thread eliminates inter-process latency and serialization overhead during fast typing animations.
- Bad: Some Cairo drawing and layout code is adapted into `windows/` rather than shared through an abstract platform interface, creating duplicate rendering logic.

## Rejected alternatives

- GTK4 overlay window on Windows: Rejected because GTK4 on Windows does not reliably support transparent, click-through, non-activating pop-up overlays without borders or window manager artifacts.
- Separate visualizer executable process: Rejected because managing a second process and passing high-frequency animation states over IPC adds unnecessary synchronization complexity and latency when an in-process thread achieves the same goal.
