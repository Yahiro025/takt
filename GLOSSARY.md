# TAKT

TAKT is a keyboard typing-sound application that plays mechanical switch audio as you type and displays an optional on-screen visualizer overlay.

## Language

**Engine**:
The background program that detects keystrokes and plays corresponding typing sounds.

**Linux edition**:
The edition of TAKT built to run on Linux operating systems.

**Windows edition**:
The edition of TAKT built to run on Microsoft Windows.

**Version**:
A release identifier, such as 0.1.0, that marks a specific release milestone.
_Avoid_: Edition (a version is a release milestone number, never a platform edition).

**Package**:
An installable file or archive used to distribute and install the application.

**Input code**:
The numeric identifier representing a physical key or mouse button, independent of the active keyboard layout.

**Sound pack**:
A directory containing audio samples and configuration data for keyboard sound playback.

**Profile**:
A selectable sound pack configuration, or the built-in default sound set.

**Visualizer**:
The pop-up on-screen keyboard overlay that visually responds to user typing.

**Control API**:
An interface for other programs to inspect settings and invoke commands, designed so that it never carries keystrokes.

**Bus helper**:
The background program that TAKT starts on Windows to carry control messages between the Engine and its other programs, never keystrokes.
_Avoid_: gdbus, daemon

**Leak guard**:
The check inside the Engine that watches TAKT's own memory and restarts it when it runs away.

**Tray**:
The notification area icon and associated menu in the desktop taskbar.

**Settings window**:
The graphical desktop window where users customize TAKT options and sound profiles.

**Input helper**:
A Linux-only privileged background component that reads raw input events from the operating system.
