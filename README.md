# takt — mechanical-keyboard sounds and visualization for Linux

**takt** plays mechanical-keyboard typing sounds on every keystroke and can show
a floating on-screen keyboard that follows the cursor. It runs as a background
service on Linux: a privileged input helper observes physical key presses and
releases, and an unprivileged engine turns them into low-latency sound through
PipeWire, with a tray menu, a CLI, a GTK settings window, and an overlay
visualizer.

It was built as a personal daily-driver tool, originally for one machine running
**CachyOS (Arch) + the Niri Wayland compositor + the noctalia bar**.

## Inspiration

takt is inspired by [Keeby](https://getkeeby.com/) (a one-time-purchase
macOS/Windows app): per-key switch sounds with pitch variety, stereo placement,
a Thock/Clack tone control, switchable sound profiles, and a floating keyboard
visualizer with cursor-follow, tilt, and a press ripple.

takt is an independent project with no affiliation to Keeby. It replicates
behavior and look-and-feel, not literal assets: Keeby's recordings, logo, and
artwork are not bundled, and third-party sound packs are never shipped in the
package. Locally imported recordings keep their source attribution, which does
not by itself grant redistribution rights.

## Features

- Passive global key capture (press / release / repeat): never grabs, blocks,
  or injects input.
- Per-key press and release samples with pitch/gain variation so repeated
  keystrokes don't sound identical.
- Stereo panning by physical key position, with a global stereo-width control.
- Thock/Clack + brightness tone pad (DSP shelving filters) with a D-Bus API.
- Switchable sound profiles: Mechvibes-compatible packs plus locally imported
  native packs; `takt --list-profiles` / `takt --check-profiles`.
- System tray menu (sound, volume, width, profile, visualizer, settings, quit),
  `takt ctl` CLI, and a GTK4 settings window with persistent settings.
- Floating keyboard overlay: fixed positions plus cursor-follow with springy
  lag, 3D tilt while moving, and a water-drop ripple on keypress.
- systemd user service and Arch packaging.

Some items are implemented but still await live acceptance on real hardware
(listening, visual checks, hardware capture); others (per-key configurator,
visualizer themes) are backlog. See `HANDOFF.md` and `docs/` for the current,
honestly-labeled status — passing unit tests alone is never reported as a
user-facing PASS here.

### Settings volume control

In **Sound**, drag the upper region of the vertical pill to set volume.
Hover, focus, or drag it to see the percentage; arrow keys adjust the
focused slider. The speaker button in the bottom cap mutes without changing
the chosen level. Adjusting volume resumes sound. See
[the implementation and verification report](docs/026-volume-control-refinement.md).

### Settings tone pad

In **Sound**, click or drag the tone pad to adjust sound character. The
white handle stays inside the pad at the full tone endpoints. Double-click
the pad or press **Home** while it is focused to reset to neutral. Arrow
keys adjust by 0.05; **Shift + arrow** uses 0.01 steps. See
[the design and verification report](docs/027-tone-pad-refinement.md),
including the Windows synthetic-modifier verification limit.

## Architecture

```
keyboard ─▶ takt-inputd (setgid input, drops privilege after opening devices)
              │ 16-byte wire msgs over a private socketpair (fd 3)
              ▼
            takt (unprivileged main process, systemd user service)
              ├─ InputCapture thread ─▶ SPSC EventTransport ─▶ PipeWire RT callback
              │                         (AudioBoundary → SampleMixer: per-key
              │                          press/release samples, pan, tone filter)
              ├─ tap ─▶ VisualizerService ─▶ takt-visualizer (child, private
              │         socketpair fd 3, 8-byte VizMessages; GTK4 + layer-shell)
              ├─ D-Bus session bus: org.takt.Takt
              │     /org/takt/Takt  org.takt.Control1 (ctl + settings window)
              │     StatusNotifierItem + DBusMenu tray at /MenuBar
              └─ settings: ~/.config/takt/settings.ini
takt-settings (GTK4 window, separate process, GDBus client of Control1)
takt ctl ...  (CLI client)
```

Design constraints:

- The PipeWire realtime callback performs zero allocation, locks, syscalls,
  IPC, or exceptions.
- Raw keystrokes are confidential: only `takt-inputd` opens `/dev/input`, and
  key events travel only over private, unnamed socketpairs — never D-Bus,
  named sockets, or logs.
- Wayland exposes no global cursor position, so cursor-follow is estimated
  from relative pointer motion (with edge re-sync and an absolute-position
  anchor probe), not read directly.

## Tech stack

| Area | Choice |
|---|---|
| Language / build | C++23, CMake + Ninja, GCC |
| Audio | PipeWire (RT callback), libsndfile, libsamplerate |
| Input | libevdev; libinput loaded via `dlopen()` after the privilege drop |
| Desktop integration | sdbus-c++ (StatusNotifierItem + DBusMenu tray, Control1 service) |
| UI (separate processes only) | GTK4, gtk4-layer-shell (overlay); the engine links no GUI toolkit |
| Config format | nlohmann-json (Mechvibes/native pack configs) |
| Service / packaging | systemd user service, Arch `makepkg` / pacman |

No Qt anywhere. See `docs/001-core-feasibility-spec.md` and
`docs/006-step-2.5-security-permissions.md` for the reasoning.

## Repository layout

```
src/          engine, takt-inputd helper, tray/D-Bus/settings, visualizer IPC
src/ui/       takt-settings GTK4 window (GDBus client only)
src/visualizer/  takt-visualizer overlay (layout, spring, ripple, cursor estimate)
tests/        one *_test.cpp per module + fake helpers (no root/hardware/bus needed)
tools/        dev-only audio/catalog audit utilities
assets/       built-in synthetic dev WAVs + icons (not recorded switch sounds)
scripts/      pack fetch/import helpers, helper install/uninstall scripts
packaging/    takt.service, takt.desktop, takt.conf, packaging/arch/PKGBUILD
docs/         numbered step reports (001–022), PRD/BRD/SDD/DSD, idea, research
```

## Build, test, verify

```sh
cmake --build build/integ-rel && ctest --test-dir build/integ-rel --output-on-failure

cmake -S . -B build/integ-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir build/integ-asan

cmake -S . -B build/integ-tsan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build/integ-tsan   # build ALL targets — tests launch fake_inputd_test_helper
TSAN_OPTIONS=halt_on_error=1 ctest --test-dir build/integ-tsan -E 'dbus_menu|control_service|kbus_client|visualizer_backdrop|sound_controls'
```

The five GTK/GLib-based tests are excluded from TSAN only (known GLib thread-pool
false positives); they still run under Release and ASAN. `sound_controls_test`
skips when no GTK display is available. Also run:

```sh
./build/integ-rel/takt --check-profiles
git diff --check
```

Builds and checks run on Linux; this project targets one Linux desktop and has
no Windows/macOS support.

## Install and run (Arch)

```sh
cd packaging/arch && makepkg -f --noconfirm
sudo pacman -U takt-0.1.0-13-x86_64.pkg.tar.zst
sudo usermod -aG takt "$USER"   # once, then reboot (a logout is not enough)
systemctl --user enable --now takt.service
takt --list-profiles
```

The helper (`/usr/lib/takt/takt-inputd`, root:input, setgid + `takt`-group
execute ACL) is the only component that opens `/dev/input/*`.

**Coming from the old `keeby` package** (pre-rename): this is a clean break with
no automatic migration. Disable and remove the old service/package first, then
install `takt` — never run both engines at once (you would hear every
keystroke twice):

```sh
systemctl --user disable --now keeby.service
sudo pacman -R keeby
sudo pacman -U takt-0.1.0-13-x86_64.pkg.tar.zst
sudo usermod -aG takt "$USER"   # then reboot
systemctl --user enable --now takt.service
```

Old settings and packs are left untouched; reconfigure under the new `takt`
paths. The old `keeby` group can be removed with `sudo groupdel keeby` once
nothing uses it.

## Sound packs and configuration

- Settings live at `~/.config/takt/settings.ini`.
- Packs live under `~/.local/share/takt/packs`.
- `takt-fetch-packs` optionally downloads community Mechvibes packs
  (user-supplied, personal use; licensing of community packs is mostly
  unverified — nothing third-party is bundled or auto-fetched).
- `scripts/import-keeby-native-packs.py` builds local packs from the user's own
  copy of the Keeby 1.10.4 sources; it never fetches audio from the network.
- The WAVs shipped in `assets/` are synthetic development fixtures, not
  recorded keyboard switches.

## Security model

- Only `takt-inputd` touches `/dev/input/*`. It runs setgid `input`, opens the
  devices, then drops privilege (zero capabilities, `NoNewPrivs`) before doing
  anything else — including loading libinput, which happens post-drop via
  `dlopen()` only.
- Execute permission on the helper is the real boundary: anyone who can run it
  can receive keystrokes, so it is executable only via the `takt` group ACL.
- Widening what the helper opens (as was done once for pointer motion)
  requires explicit user approval first.
- Full model: `docs/006-step-2.5-security-permissions.md`.

## Status and license

Current status and next steps: `HANDOFF.md`. Design docs and step-by-step
history: `docs/` (start with `idea.md`, `PRD.md`, then `001`, `002`, …).

No license has been chosen yet (`license=('custom')` placeholder): the package
is provided as-is for personal use; ask the author before any redistribution.
