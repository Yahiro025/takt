# MSYS2 UCRT64 and GCC Toolchain

**Status:** Accepted — 2026-10-06

## Context

TAKT is written in modern C++23 and depends on several external libraries: GTK4 (a graphical user interface toolkit), Cairo (a 2D graphics rendering library), libsndfile (an audio file decoding library), and libsamplerate (an audio sample rate conversion library). Building C++23 applications with these dependencies on Windows requires choosing a compiler and a package management ecosystem.

## Decision

Use the MSYS2 UCRT64 environment with GCC (the GNU Compiler Collection) as the development and build toolchain for the Windows edition. All external libraries are installed through MSYS2's pacman package manager targeting the UCRT (Universal C Runtime, Microsoft's modern C runtime library).

## Consequences

- Good: GCC provides full C++23 language support matching the Linux build environment, ensuring consistent language semantics.
- Good: Pre-compiled binary packages for GTK4, Cairo, libsndfile, and other dependencies are directly available from pacman without building from source.
- Bad: Developers must install and use the MSYS2 environment rather than standard Microsoft Visual Studio project files.
- Bad: Packaged executables require bundling MinGW and UCRT runtime DLLs (dynamic link libraries, Windows shared library files).

## Rejected alternatives

- Microsoft Visual C++ (MSVC) with vcpkg or gvsbuild: Rejected because compiling and maintaining GTK4 and its complex dependency tree under MSVC is substantially more complicated and fragile than using pre-packaged MSYS2 UCRT64 libraries.
