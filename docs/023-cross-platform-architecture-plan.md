# Step 023 — One Takt codebase for Windows 10, Windows 11, and CachyOS/Arch
Superseded for the Windows edition by docs/adr/0001–0007 and docs/025-windows-edition.md.

**Status:** Proposed completed planning document, no Windows implemented (2026-10-04).
No production code, build files, packaging, or installed binaries are modified by this
document. All `src/...` citations cite current working-tree code as inspected.
Director-reviewed proposal; this document is not an authorization to implement the
port. The requested DeepSeek V4.1 Flash:Max key/build inventory reviews are completed
(2026-10-06; scoped to those inventories, not an all-inventory or Phase-1 approval).

**Evidence bound:** Historical (2026-10-04 round): current-host `cmake` configure
`not found`, exit 127, recorded in `build/architecture/smoke/baseline.txt`
(superseded for Windows provisioning by the 2026-10-06 throwaway smoke below; this is
still not project/header/full-build proof). Historical Release 20/20, ASAN/UBSAN
20/20, TSAN 16/16 (4 documented exclusions), and 45/45 profile checks in `HANDOFF.md`
were not run here and validate Linux history only. New verification is required
before any implementation claim. Live Linux baseline is historical only.

**Verification provenance (historical, 2026-10-04 planning round):** Source
verification in this plan was done by Muse Spark 1.3 XHigh via Cursor (GOOD A/B/C/D
input/audio/control/presentation plus director synthesis); resolved session records
verify the selected Muse model, xhigh, and `resolvedModelIsFallback:false`. This is
historical evidence, not current Phase approval. Prior `core/linux/build-test`
inventories were produced by GPT/Gemini-class workers and are unaccepted except where
explicitly adopted below with Muse/director-verified evidence. There is no current old
`build/architecture/windows-input.md` — it does not exist and is not cited.

**Current evidence (2026-10-06):** Native DeepSeek V4.1 Flash:Max key/build
inventories were completed under CommandCode 1.74.1 with the installed Ponytail FULL
rules and explicit skill path (`build/wt/NativeKeyInventory-20261006` and
`build/wt/NativeBuildInventory-oclv55`; report 024 records their session evidence).
They are scoped inventories, not all-inventory reviews or Phase-1 approval. The
corrections in this plan were authored through a genuine interactive CommandCode
session in `build/wt/NativePlanCorrection-20261006` after the earlier print-mode
write attempt was blocked; the empty historical patch/evidence summary records that
earlier attempt only. The native interactive OpenCode session export
`build/wt/NativePrivacyInteractive/native-ui-session-export.json` identifies
`muse-spark-1.3-contributor-free` / `opencode` / `xhigh` and five completed
read/tool-call turns, but its final substantive review response was not persisted
after a private transport disconnect. Therefore the Muse review outcome remains
unavailable; do not claim approval or infer failure. Earlier headless HTTP 403 events
are route-specific history, not proof the requested UI route failed authentication,
provider incompatibility, or authorization unreachability. No cause of the reported
usage-limit reset is established.

Windows provisioning: MSVC Build Tools 17.14.41 (`cl` 14.44.35207), CMake 3.31.6-msvc6,
and Ninja 1.12.1 were provisioned. A throwaway C++23 `std::expected<uint16_t, const
char*>` smoke exited 0 and printed `TAKT_MSVC_CXX23_SMOKE_OK` (with a C4244 warning
from its throwaway initializer); this is not project/header/full-build proof.
WSL 2.7.13 and required Windows features were installed/enabled. `wsl --install -d
archlinux --no-launch` succeeded only to the reboot-required feature boundary; the
log says changes are not effective until reboot. No automatic restart, Arch
registration/run, Linux configure/build/tests/profiles/parity/sanitizers, or source
phase merge is proven. The user-controlled restart is the exact boundary before
native-owned WSL/Arch setup resumes. Report 024 tracks these prerequisites. Phase 0
privacy correction is not landed; Phase 1 and Phase 2 are not approved or merged.
All Linux regression/profile/parity/RT/privacy gates remain open.

**Constraint invariant:** Linux control, helper privilege scope, wire formats, and
desktop behavior remain unchanged except the explicit Phase-0 privacy correction.
No blanket `I*` framework, revisioned public Control1 schema, or general-purpose key IPC.

---

## 1. Executive architecture decision

TAKT evolves in place as a single repository supporting CachyOS/Arch x86-64,
Windows 10 x64 22H2 build 19045 (validation baseline), and Windows 11 through
compile-time selected concrete adapters at true OS boundaries. Shared portable
logic (DSP, mixing, pack parsing, settings codec, layout math, SPSC algorithm,
control/tray pure models, visualizer math) is extracted from OS headers; runtime
coordination (`EngineController`, shared render/lifetime owner) is shared; Linux
and Windows drivers are concrete build-selected files with identical narrow seams.
No runtime virtual tables on real-time paths; no aesthetic file moves.

1. **Shared core, clean extraction.** Portable algorithms become independently
   buildable after Linux input headers are confined to Linux adapters. The shared
   renderer has no allocation, locks, syscalls, IPC, or exceptions. Preserve the
   existing Linux callback's whole-call-graph RT rule. Only the Windows outer worker
   may wait and call WASAPI/COM buffer APIs; it is not claimed syscall-free.
2. **Key identity ABI preserved.** `takt::input_code::*` in new `src/key_codes.hpp`
   keeps authentic evdev numerics (0..255 keys, 272..274 buttons, 464 Fn, 465 count).
   No `KEY_*` mirrors, no dense/HID renumber. Linux macros stay in Linux adapters.
3. **Input:** Linux keeps setgid `takt-inputd` + socketpair fd 3. Windows uses
   in-process Raw Input (`RIDEV_INPUTSINK|RIDEV_DEVNOTIFY`) on a dedicated owner
   thread, scan+E0/E1 decode, never VK-only. No helper/service/driver/hook.
4. **Audio:** shared render/lifetime owner + build-selected driver. Windows is
   WASAPI event-driven shared mode (fixed-48 compatibility default + conditional
   exact-48k `IAudioClient3` low-period path), MMCSS `Audio`, never exclusive by
   default. No third-party audio engine.
5. **Control/tray:** Linux keeps `org.takt.Control1`/SNI/DBusMenu. Windows is a local
   duplex named pipe (`\\.\pipe\takt-control-<LogonSID>`, `REJECT_REMOTE`,
   initial-only `FIRST_PIPE_INSTANCE` with guard-until-shutdown, Logon SID from
   `TokenGroups` `SE_GROUP_LOGON_ID` with explicit individual-rights DACL, fail-closed
   mutual token/image auth) carrying
   settings/profiles/status/Quit only, plus native `Shell_NotifyIconW` tray on a
   hidden top-level window. One writable engine per user via settings-owner lease;
   second session fails closed.
6. **UI/overlay:** GTK4 retained for `takt-settings` only on the chosen pinned
   source-built gvsbuild stack, with clean-machine/assets/a11y/DPI proof as the
   remaining gate; overlay is a native Win32 layered window reusing Cairo draw
   routines + 2D affine shear tilt, absolute `GetCursorPos` follow, explicit
   `follow_speed`-unsupported. No Qt, no Direct2D/Composition/WARP rewrite.
7. **Paths/persistence:** both settings and user packs under
   `%LOCALAPPDATA%\takt` via `SHGetKnownFolderPath`; UTF-16 `W` APIs end to end,
   `sf_wchar_open` at both decoder sites; same-dir temp + `FlushFileBuffers` +
   `ReplaceFileW`/same-volume-move saver. No portable marker file.
8. **Privacy first.** Phase 0 removes the `last_code` field, store, diagnostic,
   two test consumers, and obsolete lock-free assertion. No application-generated
   raw-key logs, general IPC, or diagnostics. OS/admin full-memory dumps and hostile
   same-user memory inspection remain outside this isolation guarantee.
9. **Distribution:** Arch unchanged; Windows is portable ZIP proof first, then
   per-user Inno Setup installer. Opt-in HKCU Run startup. MSIX deferred. License
   blocks all redistribution until resolved.

---

## 2. Current architecture

Three binary roles: `takt` (engine + capture + PipeWire + D-Bus control/tray +
visualizer spawner + settings/packs), `takt-inputd` (privileged helper), and
`takt-settings` / `takt-visualizer` (GTK4 peers over D-Bus / 8-byte socketpair).

```text
keyboard --> takt-inputd (setgid input, drops priv, libevdev + post-drop libinput dlopen)
               | 16-byte wire::Message, AF_UNIX SOCK_SEQPACKET socketpair fd 3
               v
takt (user service): InputCapture --> KeyEventTransport (256 slots) --> AudioBoundary
                                                                          | SampleMixer (32 voices)
                     ControlService (sdbus org.takt.Control1) + TrayService (SNI/DBusMenu)
                     VisualizerService (socketpair fd 3 spawner) + Settings (POSIX INI) + SoundPack
               | 8-byte VizMessage fd 3                      | D-Bus session bus
               v                                             v
takt-visualizer (gtk4-layer-shell overlay)      takt-settings (GTK4 + GDBus + systemctl)
```

| Component | Source files | Class | Finding and source citation |
|---|---|---|---|
| Key event model | `src/key_event.hpp` | Portable minor cleanup | Includes `<linux/input-event-codes.h>` (`:6`); `kKeyboardCodeLimit=256` (`:14`); buttons 272..274 + `KEY_FN` 464 (`:16-22`); `classify_key_value` 0/1/else-Repeat (`:10-12,45-53`); `KeyEvent{code,kind,ts_ns}` monotonic (`:28-43`); `sizeof<=16` trivially copyable (`:55-57`) |
| Physical layout | `src/key_layout.hpp` | Portable minor cleanup | Pure `constexpr key_x/key_pan` on evdev `KEY_*/BTN_*/KEY_FN` (`:4,11-140`); Fn/buttons return 0.5 |
| Viz layout | `src/visualizer/viz_layout.hpp` | Portable minor cleanup | 62-key `kLayout` on evdev codes incl `{KEY_FN,"fn"}` (`:13,34-78,:72`) |
| Event transport | `src/event_transport.hpp` | Portable minor cleanup | Pure SPSC atomics, 256 slots / 255 usable, drop-newest (`:13-39,52-107`); `using KeyEventTransport` at `:118` pulls `key_event.hpp`; lock-free asserts (`:104-107`) |
| Sample mixer | `src/sample_mixer.hpp/.cpp` | Portable minor cleanup | 32-voice float PCM + biquad tone (`:104-107,173-249` / `:205-278,314-403`); bank `KEY_FN+1` (`hpp:30`); fallback `KEY_SPACE/ENTER/KPENTER/BACKSPACE` (`cpp:11,185`); tone publish mutex (`cpp:280-312,365-375`); voices/histories single-audio-owner (`hpp:104-143`) |
| Sound pack loader | `src/sound_pack.hpp/.cpp` | Needs adaptation | JSON + `src_simple` off-RT (`:229-249`) + loudness norm; `map_mechvibes_code` to evdev (`:94-122`); `resolve_pack_file` POSIX traversal checks (`:164-180`); `sf_open(path.c_str())` (`:193-196`); `list_packs` POSIX `:` + XDG (`:605-625`); IDs from `filename().string()` (`:404-423`) |
| Audio boundary | `src/audio_boundary.hpp/.cpp` | Needs adaptation | PipeWire `pw_stream/thread_loop`/SPA (`:3-6,34,37-93`); render drain-once 32-event + `<=4096` chunks (`:207-225,236-268`); swap/timeout/retire handshake (`:113-167`); `last_code` privacy defect (`hpp:34,48-49`, `cpp:245`) |
| Engine controller | `src/engine_controller.hpp/.cpp` | Needs adaptation | `lifecycle_mutex_` serializes start/stop/swap incl 500 ms RT-ack wait, `profile_mutex_` brief string reads (`cpp:16-33,52-84`, `hpp:91-104`); audio-before-capture start, capture-failure stops audio (`cpp:16-23`); `profile()` may lead audible bank on timeout/interleave (`cpp:76-83`) |
| Input capture parent | `src/input_capture.hpp/.cpp` | Platform-specific | Helper resolve override-else-next-to-exe never `$PATH` (`:40-55`); `access(X_OK)` + group diagnosis (`:81-104,147-164`); socketpair + fork/exec + `sv[1]==3` fcntl fix (`:167-195`); 5 s `Ready` poll (`:203-221`); forwarding thread single producer, poll 200 ms, EOF=lost (`:224-290`); motion viz-only while wired (`:250-268`); key tap non-Repeat + `code<256` enforces Fn/mouse viz exclusion (`:272-286`); `stop()` SIGTERM-1s-SIGKILL-reap (`:60-71,128-139`) |
| Input daemon | `src/inputd_main.cpp`, `src/libinput_loader.hpp` | Platform-specific | fd-3 validation, 1 keyboard + up to 4 pointers read-only, permanent setresgid drop, `NO_NEW_PRIVS`/`DUMPABLE=0`, `Ready` once, forward till keyboard/parent gone; pointer loss non-fatal (`:1-31,46-58,62,208-251`); libinput `dlopen("libinput.so.10")` post-drop only |
| Input wire | `src/input_wire.hpp` | Portable (keep ABI) | 16-byte `Message{type,kind,code,reserved,ts_ns}`, `Ready/KeyEvent/PointerMotion`, `static_assert(==16)` (`:30-54`); `clamp/pack/unpack_motion` (`:58-77`); helper name/env (`:80-87`); one-way helper-to-parent, EOF is gone signal |
| Control service | `src/control_service.hpp/.cpp` | Needs adaptation | `ControlHandlers/ControlState/VisualizerState` are pure values in a sdbus-bound header (`hpp:3,17-57`); methods, finite-value validation, and position errors (`cpp:35-39,142-243`). `run_ctl` is in `control_service.cpp:265-388`; `main.cpp:53-57` routes to it before starting the engine. Preserve CLI exits and Linux method signatures. |
| Tray service | `src/tray_service.hpp/.cpp` | Needs adaptation | Pure `TrayMenuState` + ids + `build_tray_menu` (check/radio/disabled/brand groups, `kTrayIdProfileBase+i`, fetch hint, viz + 7 positions, Settings/Quit) (`hpp:18-30`, `cpp:73-192`); `dispatch_tray_menu_click(id,same-snapshot)` (`:194-263`, `hpp:18-21`); effects rescan + engine setters (`:306-338`); SNI/DBusMenu publish tolerates missing host (`:340-396`); `Activate` toggle / `Scroll` +-5% / `SecondaryActivate` quit (`:351-359`); `posix_spawnp` PATH settings launch (`:266-276`) |
| DBus menu | `src/dbus_menu.hpp/.cpp` | Platform-specific | `MenuItem` tree + `(ia{sv}av)` layout + revision mutex (`hpp:16-92`); sdbus-bound serialization |
| Settings codec | `src/settings.hpp/.cpp` | Needs adaptation | Defaults + per-key warn-and-keep-default, floats via `from_chars`, profile `<=128B` no controls, dismiss int+clamp (`:79-147,:119-121`); POSIX writer mkdir/`chmod 0700`/`mkstemp`/full-write+`fflush`/`fsync`/`rename`/best-effort dir fsync (`:149-212`); `main.cpp:195-201,286-308` dirty-on-control + 500 ms main-thread save + leave-loop-before-destroy; `main.cpp:296` clears dirty before confirm (must fix on Windows) |
| Paths | `src/paths.hpp` | Needs adaptation | Narrow `asset_dir()` env-or-compile-default (`:14-16`); decoders use narrow concat / `sf_open` (`sample_mixer.cpp:101-105,155-163`, `sound_pack.cpp:193-196`) |
| Visualizer service | `src/visualizer_service.hpp/.cpp` | Needs adaptation | Resolve test-override-else-next-to-exe never `$PATH` (`:27-43`); socketpair/fork/exec + fd-3 fix + config-before-keys (`:120-179`); SIGTERM-1s-SIGKILL-reap (`:46-61,182-200`); nonblocking sender EAGAIN-carry per motion kind, else dead (`:202-273`); requested-vs-alive distinct, respawn only on enable/config (`hpp:59-88`); Linux drop-on-full can stick held keys (Windows needs epoch/reset) |
| Visualizer wire | `src/visualizer_wire.hpp` | Portable (keep ABI) | Fixed 8-byte `VizMessage`, `Key/Config/Motion`, follow `FollowCursor=6` default, dismiss 250..5000, speed steps 1..40 (`:30-120`); motion dx/dy int16 bit-cast; config `reserved` carries speed |
| Visualizer app | `src/visualizer/viz_app.cpp` + `viz_*.hpp` | Platform-specific host + portable math | Reusable Cairo draw `183-254,332-396`, shear tilt `344-356`, fixed-never-tilt `425-430`, unmapped-while-hidden (`docs/017:105-109`); Linux glue `gtk4-layer-shell`/`wl_surface` input region/`g_unix_fd_add` (`:524,771`); layout/spring/ripple/dismiss/backdrop-CSS pure |
| Settings UI | `src/ui/*` | Needs adaptation | GTK4 window; pure `settings_logic.hpp`; GDBus `TaktClient` name-watch/async-proxy/StateChanged-refresh/heap-`RawDone`/typed-getters/fire-and-forget-setters with no error surfacing (`kbus_client.hpp:20-75`, `kbus_client.cpp:18-97,99-236`); raw-`self` lifetime edge (`:38-59`); `systemctl.cpp` argv-spawn, sync `is-enabled` conflates error with disabled (`:9-43`) |
| Packaging | `packaging/*`, `scripts/*` | Platform-specific | `takt.service` graphical-session + restart-on-failure minus exit 3 (`:1-15`); `takt.desktop` (`:5`); `takt.conf` (`:1`); `PKGBUILD` root:input 2750 + ACL (`:46-54`); `LICENSE-NOTICE:1-6` no license, personal-use; `fetch-mechvibes-packs.sh:25-29` uncertain pack licenses |

---

## 3. Portability blockers

| Area | Current Linux technology | Windows requirement | Difficulty | Proposed approach |
|---|---|---|---|---|
| Key identity | Evdev macros in shared headers, mixer, pack mapping, and layout | Stable physical identities without Linux headers | Mechanical symbol refactor; numeric drift breaks packs/layouts | Project-owned `takt::input_code::*` with existing values; Linux macros stay in adapters |
| Input | Setgid helper, libevdev/libinput, private socketpair | Global background press/release/repeat in the interactive session | Device/held-state normalization, scan anomalies, session transitions | In-process Raw Input owner; scan/E0/E1 mapping, local per-device state, explicit loss/reset |
| Audio | PipeWire stream/thread loop and mapped buffers | Shared low-latency output with device recovery | Format/period negotiation, buffer pairing, quiescence and bank lifetime | Shared RT renderer/lifetime owner; concrete WASAPI shared-event driver |
| Process management | `fork/exec/dup2/waitpid` | Child launch, restricted inheritance, crash cleanup | Handle leaks, blocking pipe cancellation, job-association races | `CreateProcessW`, restricted handle list, suspended launch/job assignment, joined sender |
| IPC | D-Bus `org.takt.Control1` | Authenticated local control without key data | Anti-squatting, peer identity, bounded framing, command parity | Logon-SID restricted pipe; explicit protocol; shared handlers and validation |
| Tray | StatusNotifierItem/DBusMenu | Windows notification-area icon and menus | Shell restart, callback semantics, pinned menu snapshots | `Shell_NotifyIconW` on a top-level message window; shared menu model |
| Settings | GTK4/GDBus, INI, POSIX atomic save | Same controls, async errors, reliable per-user save | GUI lifetime, Unicode, save failures and concurrent sessions | Retain GTK views; selected client/startup adapters; Windows saver and writer lease |
| Visualizer | GTK4/layer-shell, Wayland, Cairo | Transparent, click-through, no-activate overlay | Mixed DPI, negative origins, topology changes, alpha and focus | Shared Cairo/model; native layered Win32 host; absolute cursor queries |
| Paths | XDG, narrow paths, `/proc/self/exe` | Known Folders, UTF-16, install-relative helpers/assets | Unicode, rooted/ADS/reparse containment, writable locations | `std::filesystem::path`, `W` APIs and `sf_wchar_open`; OS path functions |
| Startup | systemd user unit | Opt-in interactive-user startup | Registration, quoting, policy/status and upgrade semantics | HKCU Run adapter; no service, elevation, or restart supervisor |
| Packaging | Arch PKGBUILD/pacman | Clean-machine Windows distribution | DLL/assets/CRT closure, licensing, data-safe upgrade/uninstall | Preserve Arch; relocatable ZIP first, per-user Inno installer second |
| Build system | CMake/Ninja/GCC, pkg-config, GNU linker flags | MSVC/Ninja with native SDK and coherent dependencies | Compiler/STL features, conditional target dependencies, test assertions | One CMake project; build-selected adapters; target-scoped flags and probes |
| Tests | CTest, fake helpers, GNU wrapping, private D-Bus/broadway | Shared units and Windows backend fixtures | Port temp/env fixtures; distinguish simulated behavior from hardware proof | Retain Linux fixtures; direct renderer and decode tests, authenticated pipe integration; separate Win10/11 live gates |

---

## 4. Target architecture

```text
+===================================================================================+
|                                    TAKT ENGINE                                    |
|  Shared portable core (takt_core): mixer/tone/pack-parse/norm/settings-codec/     |
|   layout-pan/viz-math/control+tray pure models/key domain/SPSC algorithm          |
|  Shared runtime: EngineController (lifecycle/profile mutexes, taps) + shared      |
|   render/lifetime owner (mixer/controls/bank-retire/counters, strict renderer)    |
|                     |                                     |                       |
|         [Build-selected Linux]                      [Build-selected Windows]        |
|                     v                                     v                       |
|  Linux: inputd helper/fd-3/libevdev+post-drop libinput | Windows: Raw Input owner |
|   thread (scan+E0/E1, held/repeat/epoch-reset)                                            |
|  Linux: PipeWire driver (mapped buffers)           | Windows: WASAPI event-shared |
|   driver (compat + IAudioClient3, MMCSS Audio)                                             |
|  Linux: sdbus Control1 + SNI/DBusMenu              | Windows: Logon-SID pipe +     |
|   Win32 NotifyIcon/HMENU                                                                 |
|  Linux: fork/exec/socketpair viz spawner           | Windows: anon-pipe/job viz    |
|   spawner + sender thread                                                                 |
|  Linux: XDG paths + POSIX saver                    | Windows: LocalAppData + lease |
|   + ReplaceFileW saver                                                                     |
|  Linux: systemd autostart                          | Windows: HKCU-Run adapter     |
+===================================================================================+
            | (private viz socketpair / anon pipe)              | (control IPC)
            v                                                   v
 Visualizer overlay: Linux gtk4-layer-shell / Windows Win32 layered (Cairo shear)|
 Settings UI: Linux GDBus+systemctl / Windows pipe-client+HKCU-Run (same GTK4 widgets)|
```

---

## 5. Repository layout

Root paths are preserved. Only extraction/adapters add files; no mass moves.

```text
takt/
  CMakeLists.txt (factor core/runtime/platform targets, probes, flags; keep Linux --wrap)
  vcpkg.json (libsndfile/libsamplerate/nlohmann-json; Cairo/GTK from one pinned gvsbuild stack)
  assets/ (shared WAVs/icons, unchanged)
  src/
    key_codes.hpp (NEW: input_code::* same numerics, no Linux header; enables MSVC compile)
    key_event.hpp (swap include to key_codes.hpp; predicates to input_code::*)
    key_layout.hpp (macros to input_code::*; algorithm unchanged)
    event_transport.hpp (unchanged algorithm; becomes portable via key_event fix)
    sample_mixer.hpp/.cpp (KEY_* to input_code::*; DSP unchanged)
    sound_pack.hpp/.cpp (map_mechvibes_code to input_code::*; I/O split to platform paths)
    settings.hpp/.cpp (codec stays; POSIX writer stays for Linux, Windows writer added)
    control_types.hpp (NEW: extract ControlState/VisualizerState/ControlHandlers/errors from sdbus header)
    tray_types.hpp (NEW: extract TrayMenuState/MenuItem/ids/build/dispatch from D-Bus header)
    engine_controller.hpp/.cpp (unchanged contracts; Windows commands serialize on same mutexes)
    rt_audio_engine.hpp/.cpp (NEW name allowed: shared render/lifetime owner extracted from AudioBoundary)
    visualizer_wire.hpp (keep 8-byte ABI first; Windows framing carries epoch/reset alongside)
    paths.hpp (declare resolve/save/pack-dirs; definitions move to platform files)
    input_wire.hpp (unchanged 16-byte ABI)
    inputd_main.cpp / libinput_loader.hpp / input_capture.hpp (Linux-only; retain Linux macros)
    pointer_input.hpp (portable helper; Phase 1 uses input_code::* without Linux headers)
    main.cpp (Linux entry except Phase-0 diagnostic removal); Windows main_win entry added
    platform/linux/ (only implementations needing heavy SDK/process separation move here;
      keep existing Linux files until the relevant seam is extracted and verified)
    platform/windows/{input_capture_win,audio_boundary_win,control_service_win,
      tray_service_win,visualizer_service_win,paths_win,settings_store_win,
      autostart_win,win_security}.hpp/.cpp
      (reason: Win32/COM/WASAPI/pipe/tray/job/registry isolation; win_security holds
      Logon-SID/DACL/anti-squat/mutual-auth helpers)
    ui/{takt_settings_main,app,tabs,sound_controls,visualizer_tab,settings_logic}.hpp/.cpp
      (unchanged widgets/logic)
    ui/{client_transport,autostart_client}.hpp (NEW: narrow neutral interfaces)
    ui/client_transport_{gdbus,win}.cpp + autostart_client_{linux,win}.cpp
      (reason: transport-only backends; GUI stays on owner loop)
    visualizer/{viz_layout,viz_spring,viz_ripple,viz_dismiss,viz_position,
      viz_backdrop_css,cursor_estimator,cursor_probe}.hpp (Linux estimator/probe stay Linux-only)
    visualizer/viz_render_cairo.hpp (NEW: shared draw/shear routines extracted for both hosts)
    visualizer/viz_app.cpp (Linux host, unchanged behavior) + viz_app_win.cpp (NEW Win host)
  tests/ (keep fake_inputd/fake_takt_service/fake_takt_visualizer + --wrap on Linux;
    add throwaway parity unit (not permanent), driver doubles, pipe/sender/channel/DPI fixtures)
  packaging/{takt.service,takt.desktop,takt.conf,arch/PKGBUILD,takt.install} (Arch unchanged)
  packaging/windows/takt.iss (NEW: Inno per-user installer; NO PowerShell installer)
  scripts/fetch-mechvibes-packs.sh (unchanged) + scripts/fetch-mechvibes-packs.ps1
    (NEW: pack-fetch/import PowerShell equivalent only; user no-overwrite parity)
```

---

## 6. Platform API decisions

### 6.1 Input

- **Linux:** `/dev/input/event*` via setgid `takt-inputd` (libevdev, post-drop
  `dlopen libinput.so.10`), `SOCK_SEQPACKET` fd 3, `Ready`-once + EOF-gone,
  parent single-producer tap with `code<256` Fn/mouse viz exclusion.
- **Windows:** in-process background thread owning a hidden message-only window,
  `RegisterRawInputDevices(keyboard+mouse, RIDEV_INPUTSINK|RIDEV_DEVNOTIFY)`,
  `WM_INPUT` via `GetRawInputData`, scan+E0/E1+MAKE/BREAK into preserved
  evdev-valued domain, per-device held table, typematic-MAKE as `Repeat` (not fresh
  `Down`), bounded drop-newest + overflow count, epoch+reset clearing held/ripple
  on removal/session/RDP/overflow without fake sounds. Owner is sole SPSC producer;
  teardown unregister/destroy/join with transport outliving both; `DEVNOTIFY` +
  `WM_INPUT_DEVICE_CHANGE` refresh only; startup failure synchronous (no silent
  nondurable engine). Secure desktop excluded by design (suspend+clear+hide, no
  desktop switching); RDP/switch needs revalidation + cursor rebase; concurrent
  sessions governed by control lease (fail closed). Elevated-app interaction is an
  unverified live gate (record standard vs elevated, change nothing, add no
  elevation). No text APIs (`ToUnicode`/`GetKeyboardState`/`GetKeyNameText`/
  `WM_CHAR`) for identity; no logging/persistence of `RIDI_*`, handles, paths,
  scans, timing, or `last_code`; classification-only strings stay on producer stack.
- **Rejected:** low-level hooks (sync chain stall + timeouts, never fallback),
  polling/thread-hooks, HID/filter drivers (signing/elevation), `SendInput`
  injection, UIA focus tracking, VK-only mapping (collapses L/R modifiers,
  Enter/numpad-Enter, digits, nav/numpad arrows), fabricated Pause/Fn/media codes
  (E1-Pause multi-byte often no BREAK, E0-PrintScreen, EC-consumed Fn, out-of-domain
  media ignored; Fn capability-gated).
- **Primary sources:** [Raw Input overview](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-raw-input),
  [registration flags](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerrawinputdevices),
  [raw-data retrieval](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getrawinputdata),
  [message windows](https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features),
  [monotonic timing](https://learn.microsoft.com/en-us/windows/win32/sysinfo/acquiring-high-resolution-time-stamps).

### 6.2 Audio

- **Linux:** PipeWire 0.3 (`pw_stream/thread_loop`), mapped buffers, 48k stereo
  float request, latency hint `128/48000` (hint, not measured latency), eager
  `-z,now` retained (binding, not page-fault proof).
- **Windows:** WASAPI event-driven shared default. Setup (non-RT): default `eConsole`
  endpoint, COM init, copy/free mix format, build valid 48k stereo float client
  format, `Initialize` shared-event with `AUTOCONVERTPCM|SRC_DEFAULT_QUALITY`, both
  durations 0, set event before Start, record capacity/period, preallocate/warm.
  Client counts stay 48k frames even if engine runs 44.1k/96k (OS converts; tone/
  envelope constants keep meaning; never force endpoint/raw/enhancements/routing).
  Conditional `IAudioClient3` optimization uses `EVENTCALLBACK` only and a verified
  exact 48k stereo-float format. Query fundamental/min/max periods; do not force
  `MATCH_FORMAT` or promise 128 frames. Unsupported format/period or locks use a
  fresh compatibility client. Mono/multichannel/native-rate conversion belongs to
  the OS compatibility path, not a new RT converter. Worker pass (single thread):
  query padding, calculate available frames, and acquire
  only what will be filled/released, drain input once per wake (single 32-event
  budget, not per chunk), `<=4096`-frame DSP chunks over the acquired packet,
  preallocated stereo scratch only when needed, every acquired byte
  initialized and full count released (4096+1/multi-chunk included); documented
  finite maximum capacity, fail pathological before streaming. Prefill silence
  before Start; GetBuffer failure consumes nothing; ReleaseBuffer failure enters
  recovery (no rewind/replay); silence flag still advances voices/filter.
  `GetService/Release` and GetBuffer/ReleaseBuffer pairs same-thread. MMCSS `Audio`
  (task-index zero, revert on exit, report failure honestly; no process realtime/
  affinity/timer-resolution changes; `Pro Audio` only on measured need). Dedicated
  owner thread (boring auditable COM affinity) over work-queue; wait on stop/
  device/control/audio-ready handles (stop first), finite watchdog (no busy loop),
  signal-stop/join/close order (never close waited handle). Lifecycle
  stopped->initializing->streaming->recovering/unavailable->streaming, any->stopping->
  stopped; one non-RT owner orders start/stop/profile; no second worker until first
  quiescent; bank published during recovery retained till ack/quiescent adoption.
  Stop order: input producer, driver join, mixer reset, pending-bank sync adoption,
  reclaim except active, transport alive till consumer exits; init failure unwinds
  every resource (destructor cleanup alone is not restart proof). MMDevice/
  invalidation notifications never wait/unregister/release-final/decode/reset/Stop
  from callback; coalesce + wake outside; never push notifications into key SPSC.
  Unavailable-output policy: lifecycle-gated atomic, single input owner suppresses
  audio-queue pushes (viz tap independent), same-consumer finite drain without
  triggers after producer ack/ordering, voices/filter reset only with no overlapping
  render, reopen after prefill/start; no control-thread drain, no queue-index
  reinit under producer, no fabricated Ups; mixer holds voices not key state; no
  per-device ID or general IPC on audio seam. Session mute/gain/APOs and persistent
  shared session settings are independent of TAKT enabled/gain (kept separate in
  listening evidence); diagnostic loopback needs consent and never gates production.
- **Rejected:** exclusive default (fails when busy, seizes endpoint, no SRC bridge;
  explicit opt-in only with published mode/error/coexistence proof), DirectSound/
  waveOut (emulation, no event callbacks, latency), XAudio2 engine (critical
  sections, opaque scheduling; raw feeder only if WASAPI rejected), AudioGraph
  (WinRT lifetime, not narrowest), miniaudio/PortAudio/SDL3 (extra deps, still need
  recovery/ownership audit; miniaudio is fallback only with pinned backend; SDL3
  stream lock violates whole-callback zero-lock reading), ASIO (driver install,
  wrong coexistence), runtime `libsamplerate` streaming on render thread, rate-aware
  banks by resampling PCM while leaving 48k constants (invalid), whole-worker
  zero-syscall claim (COM/wait internals excluded; strict renderer only).
- **Primary sources:** [PipeWire streams](https://docs.pipewire.org/group__pw__stream.html),
  [shared initialization](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-initialize),
  [conversion flags](https://learn.microsoft.com/en-us/windows/win32/coreaudio/audclnt-streamflags-xxx-constants),
  [IAudioClient3 flags](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient3-initializesharedaudiostream),
  [legal periods](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient3-getsharedmodeengineperiod),
  [GetBuffer](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudiorenderclient-getbuffer) /
  [ReleaseBuffer](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudiorenderclient-releasebuffer),
  [Microsoft scheduling guidance](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/low-latency-audio),
  [notification restrictions](https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nn-mmdeviceapi-immnotificationclient).

### 6.3 Control IPC

- **Linux:** sdbus `org.takt.Control1` at `/org/takt/Takt`, names/signatures/exit
  0/1/2/64 preserved, `volume+N` read-then-set preserved (documented non-atomic).
- **Windows:** duplex byte-mode named pipe, deterministic local name with product/
  contract version + current Logon SID (discovery only), `REJECT_REMOTE_CLIENTS`+
  `OVERLAPPED`+`FIRST_PIPE_INSTANCE` on the initial reservation only (first guard
  handle kept alive until shutdown; subsequent owned instances created without the
  first-flag; ambiguous failure is hard error), explicit protected DACL carrying the
  actual Logon SID (not Everyone/Users/account-SID alone). NULL-default security
  descriptor is explicitly rejected: the linked pipe-security documentation says
  it grants Everyone + anonymous read and `FILE_GENERIC_WRITE` includes `FILE_APPEND_DATA` ==
  `FILE_CREATE_PIPE_INSTANCE`, so the server grants only explicit necessary
  individual client rights (read/write/attributes as needed), never blanket
  `GENERIC_WRITE`; same-logon server-instance creation is still not claimed
  preventable. Logon SID is the `SE_GROUP_LOGON_ID` entry of
  `GetTokenInformation(TokenGroups)` — `TOKEN_INFORMATION_CLASS` has no
  `TokenLogonSid` enumerant, so that name must never appear as API. All handles
  noninheritable except viz read end.
  Framed typed protocol (magic/version/opcode/bounded-length, explicit UTF-8/
  fixed-width fields; per-field + total caps from pack limits; reject
  oversize/truncated/unknown pre-allocation). Mutual auth before stateful dispatch,
  fail-closed both directions (a same-user process is an authenticated token, never
  a trusted binary): client opens `\\.\pipe\...` with SQOS `IDENTIFICATION` +
  `GetNamedPipeServerProcessId` + retained query handle + user/logon/session/
  non-elevated + canonical `takt.exe` image comparison (any query failure rejects);
  server reads bounded inert Hello + `Impersonate` (last-read identity, consistent
  with the client's SQOS identification impersonation policy) + token user/logon/
  session/integrity + always `RevertToSelf` before filesystem/profile/spawn/dispatch
  (revert failure stops worker); never authorize from client-claimed bytes; no
  admin/`SeDebugPrivilege` needed. Duplicate detection runs same checks
  (squat/unreachable/missing-Hello/mismatch is collision/auth error; never
  destroy/impersonate-up/capture). Carries Control1 settings/profile/status/actions
  only (ranges/errors per §2); follow-speed setter returns `Unsupported` (never fake
  success, never scales coords). Quit acks before owner-thread shutdown. Threat
  limit stated: stops accidents/other accounts/logons/remote/leaked handles; not
  malicious same-logon code (can squat/edit per-user install/read same-user
  memory/capture itself), admins/SYSTEM, or compromised engine/renderer; no
  secrets/keys/device strings/unbounded bytes in logs.
- **Rejected:** Windows D-Bus daemon, `WM_COPYDATA`/registered messages (UI-only),
  `ncalrpc`/COM (MIDL/activation surface), AF_UNIX without same auth policy,
  loopback TCP/HTTP (port + tokens), client-claimed PID/SID auth, named mutex alone
  (squat, no auth), integrity-RID as identity (label, not logon), raw structs/
  unbounded JSON/JSON-RPC/introspection/HTTP.
- **Primary sources:** [CreateNamedPipeW](https://learn.microsoft.com/en-us/windows/win32/api/namedpipeapi/nf-namedpipeapi-createnamedpipew),
  [pipe access rights](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights),
  [server PID query](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-getnamedpipeserverprocessid),
  [client impersonation](https://learn.microsoft.com/en-us/windows/win32/api/namedpipeapi/nf-namedpipeapi-impersonatenamedpipeclient),
  [CreateFileW/SQOS](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew).

### 6.4 Tray

- **Linux:** SNI + DBusMenu preserved (missing-host tolerant).
- **Windows:** `Shell_NotifyIconW` on hidden top-level window + own loop, GUID
  identity, `NIM_ADD` then `NIM_SETVERSION(V4)` after every ADD, `NIM_MODIFY` on
  aggregate state, `NIM_DELETE` on orderly shutdown; `TaskbarCreated` re-add +
  re-version on Explorer recreation + DPI changes (message-only window insufficient).
  Reuse snapshot-pinned pure menu (`TrayMenuState->build->dispatch(same-snapshot)`)
  translated to HMENU on UI thread (check/radio/disabled/group order, Settings/Quit);
  V4 `NIN_SELECT`/`NIN_KEYSELECT`/`WM_CONTEXTMENU` decoding; clicks enqueue to
  command owner (window proc never blocks on decode/save/spawn, never touches
  render); popup focus/dismiss + keyboard activation; tray absence/restart never
  stops audio; CLI/settings stay exit path; SNI scroll/middle parity unclaimed
  without shell test (presets remain in menu); icon/DPI clean-machine acceptance.
- **Primary sources:** [notification icon](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shell_notifyiconw)
  and [taskbar recreation](https://learn.microsoft.com/en-us/windows/win32/shell/taskbar#taskbar-creation-notification).

### 6.5 Visualizer windowing and rendering

- **Linux:** gtk4-layer-shell overlay, `wl_surface` input region, GLib fd glue;
  shared layout/spring/ripple/dismiss math preserved.
- **Windows:** `WS_POPUP` + `WS_EX_LAYERED|TRANSPARENT|TOOLWINDOW|NOACTIVATE`,
  topmost via `SetWindowPos(TOPMOST,NOACTIVATE)`, no-activation show; no caption/
  taskbar/Alt-Tab/children/focus/capture/keyboard registration; Raw Input owner
  stays in engine. `WS_EX_TRANSPARENT` passes clicks independent of alpha (opaque
  keycaps + shadow included; `HTTRANSPARENT` is same-thread only and not relied on).
  `UpdateLayeredWindow` whole small surface (position-only update may omit source);
  32bpp premult + `AC_SRC_ALPHA`; fade applied once (`SourceConstantAlpha` xor
  premultiply); never `SetLayeredWindowAttributes`-before-`UpdateLayeredWindow`.
  Cairo reuse (no Direct2D): port `draw_cb` (`viz_app.cpp:183-254,332-396`) to
  `CAIRO_FORMAT_ARGB32` premult BGRA, vector glyphs, per-DPI cached blurred shadow,
  grayscale-on-alpha (no ClearType fringes; Inter via packaged/licensed font or
  approved fallback, never silent swap claiming parity); shear tilt `344-356`
  verbatim (off-diags `tan(rx/ry)*0.5`, diag `(1-0.02*tilt_mag)*appear_scale`,
  center-panel, +-14 deg cap, finite bounds from transformed corners + margin for
  tilt+scale+24-DIP shadow); fixed modes never tilt (`425-430`); bitmaps/brushes/
  layouts/DIB reused till size/DPI/device change; static moves without repaint.
  Show only after complete initial config/frame; first key appearance snaps
  (`snap_to_target`), spring lag thereafter; unknown approved activity extends
  dismiss without rect; hide HWND after fade, stop timers, idle blocks on channel;
  never permanently visible transparent fullscreen HWND. No elevation/UIAccess/
  injection/secure-desktop switching. Cursor/monitor/clock per §7 seam. Fullscreen:
  topmost targets normal/borderless composed apps; exclusive/flip/MPO/protected/
  anti-cheat/secure may hide overlay (documented, never forced); hide-while-idle,
  no whole-screen capture (offscreen bitmaps + cropped overlay-only live evidence).
- **Rejected:** Direct2D 1.1 true-perspective/Composition/WARP branches, new
  graphics engine, mesh/extruded-keycap model, whole-monitor copies, per-frame
  font/alloc lookups, `timeBeginPeriod` for cosmetic overlay, zero-impact claims.
- **Primary sources:** [layered-window hit testing](https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features#layered-windows),
  [UpdateLayeredWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-updatelayeredwindow),
  [premultiplied alpha](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-blendfunction),
  [GetCursorPos](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getcursorpos),
  [signed virtual screen](https://learn.microsoft.com/en-us/windows/win32/gdi/the-virtual-screen),
  [per-monitor DPI](https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows).

### 6.6 Startup and lifecycle

- **Linux:** systemd user unit (graphical-session, restart-on-failure minus exit 3)
  via `systemctl --user` preserved.
- **Windows:** opt-in HKCU `...\\CurrentVersion\\Run` single TAKT value, quoted
  absolute engine path, off unless opted in, no HKLM/elevation; 260-char command
  validated-not-truncated; upgrades touch own value only; portable moves re-register;
  Start launches authenticated install engine, Stop Quits current-logon owner only
  (other-session unreachable is diagnostic, never kill); autostart UI reads real
  registration/status async with error/policy reporting. Startup-shortcut
  (current-user `FOLDERID_Startup`) is legitimate alt (best for registered portable;
  inspectable `.lnk`, no command-string ambiguity); never both. Task Scheduler not
  default (only on concrete delay/condition need: current-user `INTERACTIVE_TOKEN`,
  LUA, no password/S4U/Highest/SYSTEM, honor disabled, no systemd-supervisor
  imitation). Windows service rejected (session 0 isolation). MSIX `startupTask`
  only if MSIX chosen (manifest/API states honored, never fight Task Manager).
- **Primary sources:** [Run keys](https://learn.microsoft.com/en-us/windows/win32/setupapi/run-and-runonce-registry-keys)
  and [interactive-service isolation](https://learn.microsoft.com/en-us/windows/win32/services/interactive-services).

### 6.7 Paths and persistence

- **Linux:** XDG (`~/.config/takt/settings.ini`, `~/.local/share/takt`), POSIX saver.
- **Windows:** executables/assets/dependency DLLs install-relative (portable ZIP
  relocates; never save into install dir); durable settings + lease + user packs in
  current-user `FOLDERID_LocalAppData\takt\...` (no roaming of session startup);
  shortcuts in current-user Startup/Programs (never all-users); text UTF-8 explicit,
  OS calls `W` UTF-16. `CoTaskMemFree` even on error; growing exe buffers; checked
  conversions; `std::filesystem::path` as filesystem type (no `.string()`
  round-trips); no silent normalization/case-fold; opaque ID vs display name;
  non-ASCII round-trip; 128-byte/control-char profile constraint as UTF-8 bytes.
  Both decoder sites via `sf_wchar_open` (loader work, never render; `sf_open` UTF-8
  not proven Unicode; `sf_open_fd` CRT warning; no `wchar` byte-swap for reference
  wording). Untrusted-pack hardening extends `sound_pack.cpp:164-180`: reject rooted
  (`C:\`, `\`), drive-relative (`C:foo`), UNC/device/extended (`\\`, `\\?\`, `\\.\`)
  in pack JSON; reject ADS colons, embedded NUL/controls, trailing dots/spaces with
  surprising canonicalization, reserved DOS names; canonical resolved containment
  including junction/symlink/reparse (separator conversion is not containment);
  legitimate Windows relative paths remain allowed (no blanket backslash reject);
  checked JSON UTF-8 conversion; check-vs-open TOCTOU stated limit until
  handle-based reads (`sf_open_virtual` only if CRT/threat model demands); packs
  never select executables/DLLs. Saver: same-dir `CREATE_NEW` unique temp + user ACL
  + checked full writes + `FlushFileBuffers` + close + `ReplaceFileW` (exists) /
  same-volume move (create); saved-generation advances only on success;
  `WRITE_THROUGH` unsupported; no dir-fsync equivalence; partial-rename preserves
  last-good + evidence; no admin volume flush; crash-inject every step.
- **Primary sources:** [Known Folders](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shgetknownfolderpath),
  [file flush](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-flushfilebuffers),
  [replacement semantics](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-replacefilew).

---

## 7. Interface boundaries

| Seam | OS behaviors | Why scattered ifdefs are insufficient | Selected implementations | Leak avoidance | RT cost | HW-free test |
|---|---|---|---|---|---|---|
| Key domain (one shared definition, not an OS interface) | Linux macros / Windows scan map produce same IDs | Transitive header coupling blocks shared TUs | One `key_codes.hpp`; two input adapters map to it | No OS types/macros in shared headers | None (constexpr) | Throwaway parity TU plus behavioral units |
| Input producer | Helper+socketpair+`Ready`/EOF / Raw Input owner+DEVNOTIFY+epoch-reset | Process vs in-process thread arch | `input_capture_linux` / `input_capture_win` | Produces pure `KeyEvent` only | Producer push only (SPSC) | Scripted decode + arrival/removal/reset/overflow fixtures |
| Audio driver | PipeWire mapped buffers / WASAPI acquire-render-release + compat/`IAudioClient3` | SDK includes + threading diverge | `audio_boundary_linux` / `audio_boundary_win` borrowing shared owner | Driver never owns banks/DSP | Strict renderer direct call | Mock buffers + output-memory/chunk/format/period/failure fixtures |
| Control IPC | D-Bus object / Logon-SID pipe + mutual auth + framed protocol | Protocol divergence total | `control_service_linux` / `control_service_win` over `control_types` | Handlers are values/callbacks only | Off-RT | Loopback pipe/bus + auth/framing/command-parity fixtures |
| Tray | SNI/DBusMenu / NotifyIcon-V4/HMENU | Event-loop divergence total | `tray_service_linux` / `tray_service_win` over `tray_types` | Pure `TrayMenuState`/actions only | Off-RT | Menu-builder/dispatcher + Explorer/DPI survival (live part separate) |
| Viz spawner/channel | fork/exec/fd-3/SOCK_SEQPACKET / `CreateProcessW`/anon-byte-pipe/job+sender | Lifetime/inherit divergence total | `visualizer_service_linux` / `visualizer_service_win` | Child learns keys/config/epoch only | Sender thread off-RT | Split-read/backpressure/cancel/job/orphan fixtures |
| Viz host/render | layer-shell/Wayland / layered-HWND/Cairo-premult | Windowing stacks diverge | `viz_app` / `viz_app_win` over `viz_render_cairo` | Host never learns control/lease/paths | Off-RT | Offscreen Cairo exact-frame + opaque-hit manual pass |
| Paths/persist | XDG/POSIX / KnownFolder/UTF-16/`ReplaceFileW`+lease | Syscall divergence total | `paths_linux`+POSIX saver / `paths_win`+Win saver | Return `std::filesystem::path`/values | Off-RT | Temp-dir + hostile-name + crash-inject matrix |
| UI transport | GDBus+systemctl / pipe-client+HKCU-Run | IPC/registry divergence | `client_transport_gdbus/win`, `autostart_client_linux/win` | GUI never touches handles/threads | Off-RT (marshaled) | Fake control-only engine + cancel/offline/error fixtures |

Sketches show expected shape with complete ownership, not implementation code:

```cpp
// Key domain: distinct namespace, same values, no mirrors. Sketch only; every
// key actually referenced by migrated files must be defined (e.g. KpEqual=117).
#pragma once
#include <cstdint>
namespace takt::input_code { // OWNER: shared headers; Linux adapters map macros TO here
inline constexpr uint16_t A = 30, Space = 57, MouseLeft = 272, Fn = 464, KpEqual = 117;
inline constexpr uint16_t KeyboardCodeLimit = 256, KeyCodeCount = 465;
constexpr bool is_pointer_button(uint16_t c) noexcept;
constexpr bool is_supported(uint16_t c) noexcept;
} // namespace takt::input_code
```

```cpp
// One shared owner; driver borrows it and transport. Driver must join before teardown.
class RtAudioEngine {
public:
  // Called once per output wake; bounded 32-event drain, never repeated per chunk.
  void consume_events(KeyEventTransport& transport) noexcept;
  // Validated caller-owned 48k stereo float storage; at most 4096 frames per call.
  void render(float* out48kStereo, uint32_t frames) noexcept;
private:
  SampleMixer mixer_; // single-audio-owner voices/cursors/PRNG/histories/bank ptrs
  AudioCounters counters_; // aggregates ONLY, no last_code
  std::vector<std::unique_ptr<const SoundBank>> retired_; // off-RT reclamation only
};
```

```cpp
// Control seam: transport-neutral values; adapters translate.
enum class ControlError { InvalidArgument, ProfileFailed, Unavailable,
                          Unsupported, ShuttingDown, IoFailure };
struct ControlHandlers { // OWNER: engine command owner; adapters call, never store
  std::function<ControlState()> get_state;
  std::function<std::expected<void,ControlError>(const std::string&)> set_profile;
  std::function<void(bool)> set_enabled; /* ... volume/width/tone/viz/quit ... */
};
```

```cpp
// Tray seam: pure snapshot build + same-snapshot dispatch.
struct TrayMenuState { bool enabled; float volume, width; std::string profile;
  std::vector<PackInfo> profiles; bool viz_enabled; std::string viz_position; };
// OWNER: command owner builds; Win translates built tree to HMENU on UI thread.
std::vector<MenuItem> build_tray_menu(const TrayMenuState&);
void dispatch_tray_menu_click(int32_t, const std::vector<PackInfo>& same_snapshot,
                              const TrayActions&);
```

```cpp
// Viz channel framing (byte stream, never one-read==one-datagram).
struct VizFrame { uint8_t magic_ver, opcode; uint16_t len; /* bounded payload */ };
// OWNER: engine sender serializes config-before-keys + epoch/reset/held-resync;
// renderer validates/truncation-checks before model input, EOF hides.
```

```cpp
// Representative off-RT client methods; complete control parity is required.
// Build-selected concrete implementation; callbacks run on the GTK owner context.
class ClientTransport {
public:
  void get_state(std::function<void(std::expected<EngineState,ControlError>)>);
  void set_volume(double, std::function<void(std::expected<void,ControlError>)>);
  void cancel() noexcept; // owner cancels/join-completes work before destruction
};
```

---

## 8. CMake/build strategy

- **Targets:** `takt_core` (STATIC, portable; Phase 2 includes only the portable
  pieces actually delivered then: mixer/tone/pack-parse/codec/layout/SPSC-algorithm/
  key-domain/viz-math. Pure control/tray models join this same target only when
  Phase 6 actually extracts them; no stubs, duplicates, or second target
  architecture. Links sndfile/samplerate/nlohmann-json/Threads); `takt_runtime`
  (STATIC, EngineController + shared render/lifetime owner + build-selected
  `platform/{linux,windows}/*`); `takt` (engine exe), `takt-inputd` (Linux only),
  `takt-settings` (GTK4 + selected `client_transport_*`/`autostart_client_*`),
  `takt-visualizer` (Linux GTK/layer-shell; Windows Win32+Cairo).
- **Flags:** Linux `‑Wall ‑Wextra`, `LINKER:-z,now` retained (eager binding, not
  page-fault proof). Windows `NOMINMAX/WIN32_LEAN_AND_MEAN/UNICODE/_UNICODE`,
  MSVC `/W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc`; assert-based tests keep
  assertions enabled on both toolchains (`-UNDEBUG` GCC / `/UNDEBUG` MSVC). No
  invented toolset-version claims.
- **C++23 + probes:** `CMAKE_CXX_STANDARD 23`, pinned compiler/STL; feature probes
  for `std::expected`, `std::from_chars` float, atomic lock-free, `std::filesystem`
  wide behavior — compiler minima are not STL-feature proof.
- **Deps:** Linux requires PipeWire/libevdev/libinput/sndfile/samplerate/sdbus-c++/
  JSON/threads + GTK4/layer-shell for peers (unchanged). Windows selects SDK imports
  (user32/shell32/ole32/avrt; uuid only if chosen symbols need it; Kernel32 via
  runtime) + sndfile/samplerate/JSON/Cairo; confirm precise imports in the
  implementation build, not a guessed manifest.
- **`--wrap` retention:** keep `CMakeLists.txt:163-172` GNU `--wrap=pw_*` Linux mocks.
  Windows uses compile-time driver doubles/static adapters, never runtime
  `IAudioOutput` polymorphism to work around `--wrap`.
- **CRT/GTK coherence:** one pinned MSVC x64/Ninja stream and CRT variant across all
  dependencies. `vcpkg.json` provides libsndfile/libsamplerate/nlohmann-json.
  Use Cairo from the same pinned source-built gvsbuild stack as GTK, for both
  settings and overlay; do not bundle a second vcpkg Cairo beside it.
  [Official GTK Windows guidance](https://www.gtk.org/docs/installations/windows/)
  endorses [gvsbuild](https://github.com/wingtk/gvsbuild) for Visual Studio. Its
  downloadable CI ZIPs are untested and not promised timely security updates:
  build and pin the selected sources instead. Prove DLL closure, icons/themes,
  compiled schemas/fonts, clean-machine startup, mixed-DPI and keyboard/Narrator.
  [GTK accessibility guidance](https://docs.gtk.org/gtk4/section-accessibility.html)
  applies to TAKT custom widgets too; an AccessKit-capable GTK build alone does not
  supply missing widget semantics. Any Rust toolchain needed for AccessKit is a
  justified build-only accessibility dependency, not another application framework.
  Do not mix MSYS2 and MSVC binary assumptions.
- **Configuration:** reject unsupported OSes; keep Linux pkg-config discovery and
  helper-only libinput headers inside the Linux branch (never link libinput into
  the privileged helper). A core-only mode builds a real library/test subset,
  not fake shipped executables. Enabling an application target requires its actual
  dependencies; missing GTK/PipeWire/SDK support is an error, never a silent skip.
  Keep `/UNDEBUG` or `-UNDEBUG` on existing assert-based tests in Release.

```cmake
if(WIN32)
  # Select native Windows sources, SDK imports, and the pinned dependency roots.
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Select existing Linux sources and conditional pkg-config dependencies.
else()
  message(FATAL_ERROR "TAKT supports Linux and Windows only")
endif()
```

---

## 9. Test strategy

- **Tier 0 — Throwaway parity (temporary only):** Linux-macro numeric equality TU
  for `input_code::*`. Allowed as a throwaway file, never a permanent copy-only
  constants test. Deleted after proof; behavior is pinned by functional tests.
- **Tier 1 — Shared portable units (both compilers):** SPSC concurrency, mixer PCM/
  voice-pool/tone-stability, pack JSON/rate/norm, key layout/pan, viz math/spring/
  ripple/dismiss, settings codec/clamp, menu build/dispatch snapshot-pinning.
  Pack/mixer temp fixtures must port `/tmp`/mkdtemp + real-file decoding (deleting
  an include does not port them).
- **Tier 2 — Seam/ownership doubles:** engine start-failure rollback + hot-swap via
  fake audio/input drivers; shared render 0/1/4096-frame, 32-event budget,
  FIFO/defer, drop-newest, repeat/unsupported suppression, pan/width/gain/enable,
  PRNG histories, all three playback policies with catalog goldens
  (`native_catalog_audio_policy_test:148-242`) and 44.1->48k/sprite behaviors
  (`sound_pack_test:138-157`); stopped-swap/concurrent-ack/timeout-retain/restart-
  after-active-or-pending (`audio_boundary_test:232-387`, `sound_pack_test:647-695`);
  immediate restart after every init-failure stage; no permanent forwarding-only
  wrapper-calls-module tests (acceptance exercises visible behavior + ownership).
- **Tier 3 — Platform fixtures (headless where possible):** Linux `dbus-run-session`
  control/menu, broadway backdrop, `--wrap` PipeWire mocks. Windows: raw-input decode
  (standard/E0/E1/E1-Pause/PrintScreen/L-R/numpad/typematic/media-ignored to
  canonical codes/kinds/unknown-ignored + overflow/reset/removal + single-producer);
  WASAPI doubles (zero/full padding, full-byte init/release, 4096+1/multi-chunk with
  one budget, exact-format rejection and fixed 48k stereo-float client packets,
  `IAudioClient3` locks, compat fallback, pathological-capacity rejection,
  start/stop notifications, missing endpoint/service-down, GetBuffer no-advance,
  ReleaseBuffer-failure reset and exact stereo packet stride); pipe auth/framing/
  command-parity; tray snapshot/DPI/Explorer fixtures; viz split-read/backpressure/
  cancel/job/orphan/epoch fixtures; Cairo offscreen exact-frame (transparent-zero,
  premult edges, no opaque rect, shadow retained, opacity-once, shear corners vs
  zero-tilt, margin at max tilt+scale+shadow, grayscale glyphs; rest-compare to Linux
  palette/layout allowing renderer AA differences, never byte-identical
  cross-renderer); settings fake-engine async cancel/offline/error + every control.
- **Permanent rules:** no permanent source-grep regression tests; no permanent
  copy-only constants tests; no `IAudioOutput` runtime polymorphism in production
  DSP for testability; instrument strict render (alloc/free/locks/exceptions/
  syscalls) and outside-seam APIs separately (never hide expected wait/COM or claim
  whole worker syscall-free).
- **Live proof vs CI:** CI proves fixtures + Linux sanitizers + Windows ASAN +
  headless platform doubles. Live user/hardware proof (Win10 22H2 + Win11 typing/
  hearing/click-through/DPI/Narrator/RDP/sleep/device-change/coexistence/load) is
  separate Phase-10 evidence per `AGENTS.md:108-110`. No numeric score, no PASS
  without the live column.

---

## 10. CI matrix

| Runner | Toolchain/target | Config | Scope and exclusions |
|---|---|---|---|
| Arch container | Pinned GCC baseline, Ninja | Release `-Wall -Wextra` | All enabled tests; packaging check as packaging changes land |
| Arch container | Same GCC/STL baseline | ASAN+UBSAN `-fsanitize=address,undefined` | All enabled tests including GTK fixtures and leak/UB checks |
| Arch container | Same GCC/STL baseline | TSAN `-fsanitize=thread` | Exclude only documented `dbus_menu/control_service/kbus_client/visualizer_backdrop`; build fake helpers first |
| Arch container | Pinned supported Clang + probed STL | Release | Compile and run applicable behavior tests; do not guess a minimum version |
| Windows Server 2022 | Pinned MSVC x64/Ninja + probed C++23 STL | Release `/W4 /permissive- /utf-8` | Shared units and Windows backend fixtures as implemented; ZIP after application targets exist |
| Windows Server 2022 | Same MSVC and dependency CRT | ASAN `/fsanitize=address /MD` | Memory/ownership fixtures; disable incompatible `/RTC`, `/ZI`, incremental link; no TSAN/UBSAN/leak equivalence |
| Win10 22H2 + Win11 hardware | MSVC x64 Ninja | Release interactive | Live typing/hearing/overlay/tray/DPI/Narrator/RDP/sleep/device/coexistence (Phase 10, user-authorized) |

No Windows TSAN pretending: Linux TSAN does not prove Windows-driver concurrency;
Windows ASAN + ownership stress are supplementary. CI starts in Phase 2 with the
portable targets and grows every phase; do not promise unimplemented application/
backend targets in Phase 2. Phase 0/1 use Linux checks and temporary MSVC header smoke.
Live Win10/11 gates remain separate from Windows Server CI.

---

## 11. Packaging

- **Arch preserved:** `PKGBUILD`/`takt.install`/`takt.service`/`takt.desktop`/
  `takt.conf` unchanged; helper `root:input 2750` + ACL; exit-3 restart exclusion kept.
- **Windows Stage 1 — Portable ZIP (first):** relocatable bundle (`takt.exe`,
  `takt-settings.exe`, `takt-visualizer.exe`, proven runtime DLLs, `assets/`);
  state in per-user `%LOCALAPPDATA%\takt`; no installer privilege/registry effects;
  proves clean-machine run without MSYS2/dev PATH. ZIP-portable never implies
  startup-registration-survives-move. No invented portable marker (`takt-portable.ini`
  forbidden).
- **Windows Stage 2 — Per-user Inno Setup (regular):** `%LOCALAPPDATA%\Programs\Takt`,
  Start Menu settings shortcut, optional HKCU Run launch, own uninstall/upgrade;
  no all-users/helper-group/setgid/service/UAC. Orderly current-session Quit on
  upgrade; refuse (never kill) when another session holds the lease. Preserve
  settings/packs by default; remove only installer-owned entries/shortcuts unless
  user explicitly opts into data removal. No gratuitous PowerShell installer when
  Inno is chosen. MSIX deferred (signing/trust, store/capability policy, child/job/
  pipe + GTK-resource + immutable-asset + pack-path/virtualization + uninstall-data
  proof; full-trust is not AppContainer; package dir never holds writable state).
- **Startup:** opt-in only; HKCU Run default / Startup-shortcut alt (§6.6 rules).
- **License block:** `packaging/arch/LICENSE-NOTICE:1-6` (no license, personal-use)
  + `fetch-mechvibes-packs.sh:25-29` (uncertain third-party pack licenses) block ALL
  redistribution (imported Keeby catalogs, codec DLLs, test-ZIP sharing) until
  author/dependency/asset licensing resolves. Private local test ZIP is not release
  permission. No installer runs privileged Linux scripts or bundles personal imports.
- **Pack/fetch parity:** Linux `fetch-mechvibes-packs.sh` + `import-keeby-native-
  packs.py` stay; Windows adds only a pack-fetch/import PowerShell equivalent with
  user no-overwrite parity (explicit destination, completed-directory-atomic write,
  never overwrite user packs silently). CRT/assets/fonts/schemas/startup-opt-in/
  clean-machine/upgrade/uninstall/user-data policy are installer acceptance gates.

---

## 12. Migration plan

Every phase updates the next numbered implementation report and root `HANDOFF.md`
with observed checks and open live gates. File names below are proposed new files;
all `platform/`, `ui/`, and `visualizer/` source additions live under `src/`.
Existing Linux targets remain runnable throughout; rollback is a phase-local
patch reversal, never a destructive git operation or user-data deletion.
Fast means DeepSeek V4.1 Flash:Max; Good means Muse Spark 1.3:XHigh.
Workers edit isolated `build/wt/` copies; the director reviews, backs up the real
tree, validates a patch before applying, and verifies once after integration.
No staging/commit/push without an explicit user request.

### Phase 0: Baseline privacy removal (prerequisite, separate from portability)

- **Goal:** delete raw key-identity retention/logging; retain aggregates only.
- **Files:** `src/audio_boundary.hpp:34,48-49`, `src/audio_boundary.cpp:245`,
  `src/main.cpp:315`, `tests/audio_boundary_test.cpp:81,95`.
- **Change:** remove `last_code` field + every store + lock-free assert + shutdown
  `fprintf` + both test consumers; update memory-layout/static asserts (layout
  update, not behavior repin); keep `presses/releases/repeats/consumed_total/
  budget_exhausted/dropped/voices_started/voices_dropped`; forbid carrying the
  field into any portable counter model or Windows status/log/IPC/crash/diagnostic.
- **Worker:** Fast (mechanical removal).
- **Tests:** existing Linux suite must still pass; negative no-key
  diagnostic/control-behavior evidence (status/logs carry aggregates only).
- **Acceptance:** all five sites gone; aggregates intact; no key material in
  status/logs/diagnostics; no new portable key-holding struct.
- **Dependencies:** none (blocks every later phase).
- **Rollback:** revert single targeted patch.
- **Risks:** stale assertions expecting `last_code` (update tests in same patch).

### Phase 1: Key identity ABI (portability slice; KEY IDENTITY ONLY)

- **Goal:** decouple shared headers from `<linux/input-event-codes.h>` with zero
  Linux behavior change. Scope is §15 exactly; no extras.
- **Files:** NEW `src/key_codes.hpp`; edit `src/key_event.hpp`, `src/key_layout.hpp`,
  `src/sample_mixer.hpp/.cpp`, `src/sound_pack.cpp`, `src/visualizer/viz_layout.hpp`,
  `src/input_capture.cpp` (one-token `input_code::KeyboardCodeLimit` qualification),
  `src/pointer_input.hpp` (`input_code::MouseMiddle`/`is_pointer_button`; no Linux
  header), `tools/catalog_mapping_render_audit.cpp` (key count/predicate and
  expected-key constants), `tools/native_wav_audit.cpp` (A and optional Space audit
  indexing), `tools/sound_fidelity_probe.cpp` (the separate 25-key named probe set);
  update the six shared test sources in §15; use a temporary parity TU under `build/`.
- **Change:** `takt::input_code::*` same numerics; remove the old predicate/count
  names rather than aliasing them, and migrate every caller. Linux macros remain in
  `inputd_main.cpp`/`input_capture.hpp`/`libinput_loader.hpp`, plus the one
  behavior-neutral token qualification in `input_capture.cpp`; capture/helper
  privileges, wire, and process logic remain unchanged. Wire ABIs stay exactly
  16-byte/8-byte; no `KEY_*` mirrors, dense/HID renumber, or permanent copy-only
  tests. Every referenced key must be defined, including `KpEqual=117`.
- **Worker:** Fast (mechanical refactor).
- **Tests:** Tier-1 units + `--check-profiles`; throwaway parity TU (numeric equality
  vs Linux macros) compiled on Linux, header smoke on MSVC; deleted after proof.
- **Acceptance:** all applicable Linux Release/ASAN/UBSAN/TSAN tests and every
  locally available profile pass; shared headers compile without Linux headers; no
  old predicate/count alias remains in migrated TUs. No wire, privilege, mixer,
  pack-policy, or Fn/mouse-tap behavior change.
- **Dependencies:** Phase 0. **Rollback:** revert Phase-1 patch. **Risks:** missed
  callsite/value drift (throwaway asserts + functional tests).

### Phase 2: Core portability and path abstraction

- **Goal:** `takt_core` builds on GCC + MSVC with the portable pieces actually
  delivered by this phase; platform paths/settings split; CI starts.
- **Files:** `CMakeLists.txt`, `src/settings.cpp`, `src/sample_mixer.cpp`,
  `src/sound_pack.cpp`, `src/paths.hpp`, NEW `platform/linux/paths_linux.cpp`,
  NEW `platform/windows/paths_win.cpp`, NEW `platform/windows/settings_store_win.hpp/.cpp`,
  NEW `.github/workflows/ci.yml`; update OS path/store helpers and every portable
  test's temp-dir/environment fixtures.
- **Change:** settings codec stays; writers split — POSIX writer stays, Windows
  `settings_store_win` is implemented here and Phase 6 reuses it (no second saver).
  Pack discovery/containment splits (XDG vs KnownFolder); implement `sf_wchar_open`
  at both decoder sites, `src/sample_mixer.cpp` and `src/sound_pack.cpp`. Preserve
  canonical containment including junctions/symlinks/reparse points; legitimate
  relative paths remain allowed; state the check/open TOCTOU limit. No Windows
  controller/UI implementation in this phase.
- **Worker:** Good (filesystem security).
- **Tests:** Execute C++23 feature probes (`std::expected`, float `from_chars`,
  atomic lock-free, wide `std::filesystem`); Unicode KnownFolder filesystem/decoder
  paths; `settings_test` writer failure/crash matrix (short/full write, flush/close,
  create/replace/move; preserve last-good data and update saved generation only on
  success); `sound_pack_test` full §6.7 hostile-name/reparse containment matrix
  (relative separators allowed; check/open TOCTOU limit stated) and portable temp
  fixtures. Build with MSVC and GCC; keep assert-based tests enabled (`-UNDEBUG` /
  `/UNDEBUG`).
- **Acceptance:** probes and both matrices executed green; Windows-specific matrix
  runs on actual Windows; GCC has no Linux regression; required enabled-dependency
  failures are configuration errors, never silent skips; no later-phase work and no
  new dependencies. **Dependencies:** Phase 1. **Rollback:** revert Phase-2 patch.
- **Risks:** Windows canonicalization surprises (matrix + stated TOCTOU limit).

### Phase 3: Shared render/lifetime extraction

- **Goal:** extract shared render/lifetime owner from `AudioBoundary`; PipeWire
  stays in Linux adapter. Preserve bank/tone publication lifetime exactly.
- **Files:** NEW `src/rt_audio_engine.hpp/.cpp`; edit `src/audio_boundary.hpp/.cpp`
  and the controller/renderer contract tests; change controller callsites only as needed.
- **Change:** move strict renderer + mixer/controls/bank-retire/counters into shared
  owner; keep swap-timeout-is-not-error + no-free-on-timeout + prune-after-ack/
  stop-join-sync-adoption; keep tone prune-before-active rule; keep event-before-mix
  adoption order (events at boundary may trigger-then-discard while counting);
  keep `profile()`-may-lead-audible + A/B interleave distinction internally (no public
  revisioned protocol, no Linux lock rewrite); keep failure-cleanup/restart contract
  precise (destructor cleanup alone is not restart proof).
- **Worker:** Good (audio concurrency).
- **Tests:** `audio_boundary_test`, `engine_controller_test`, TSAN-16; deterministic
  source/render fixture (fixed bank + fixed 32-event sequence + fixed tone/gain/
  width + PRNG seed) proving PCM equivalence pre/post extraction; stopped-swap/
  concurrent-ack/timeout-retain/restart cases.
- **Acceptance:** fixture bit-equivalence + Linux live listening regression (neutral
  controls, default/legacy/catalog/sprite) — fixture alone is not unobserved proof.
  Zero alloc/lock/exception/syscall/IPC/file in strict renderer (instrumented);
  outside-seam waits/COM separate. **Dependencies:** Phase 2. **Rollback:** revert
  Phase-3 patch. **Risks:** bank/tone lifetime regression (TSAN + fixture + live gate).

### Phase 4: Windows WASAPI driver

- **Goal:** concrete event-shared driver borrowing the shared owner (§6.2).
- **Files:** NEW `platform/windows/audio_boundary_win.hpp/.cpp`,
  NEW `tests/audio_boundary_wasapi_test.cpp`; integrate a finite, actual-device
  smoke executable for validation (not a fake shipped TAKT application).
- **Change:** compat fixed-48 path + conditional exact-48k `IAudioClient3` path;
  single-thread acquire-render-release, once-per-wake 32-budget, `<=4096` chunks,
  fixed scratch, finite capacity bound, prefill, Get/Release-failure recovery,
  MMCSS `Audio`, stop/join/recovery ordering, notification discipline, unavailable-
  drain-with-ack policy; session mute/APO separation.
- **Worker:** Good (WASAPI specialist).
- **Tests:** doubles inspect actual output memory (zero/full padding, full-byte
  init/release, 4096+1/multi-chunk one-budget, exact-format acceptance/rejection,
  fixed stereo-float packet bytes, `IAudioClient3` locks, compat fallback,
  pathological-capacity rejection, start/stop notifications, missing endpoint/
  service-down, GetBuffer no-advance, ReleaseBuffer reset and packet stride);
  concurrency/interleave + stop/start/recovery + ack-ordering cases. Native-rate/
  mono/multichannel conversion is verified on actual WASAPI endpoints, not by a
  mock that pretends to implement Windows' converter.
- **Acceptance:** detailed harness green (never bare `harness-no-error`);
  instrumented strict renderer clean; live endpoint hearing (neutral controls,
  48k + 44.1k native, built-in + USB/headphones, mono/multichannel where available,
  0/50/100% gain, disable-during-voices, tone/width, dense typing, coexistence
  music/video/calls + CPU/IO/GPU load, onset percentiles by approved external
  method, unplug/replug/default-change/format-change/sleep-resume, stop/restart/
  quit-while-typing, no stale burst/doubling/leak/second-consumer). **Dependencies:**
  Phase 3. **Rollback:** revert Phase-4 patch (delete driver + tests). **Risks:**
  underrun/recovery gaps (bounded chunks + live load gate).

### Phase 5: Windows Raw Input capture

- **Goal:** in-process capture per §6.1 with held/repeat/reset/session honesty.
- **Files:** NEW `platform/windows/input_capture_win.hpp/.cpp`,
  NEW `tests/raw_input_decode_test.cpp`; add the minimal real Windows headless
  entry composing input, shared engine and WASAPI. Phase 6 extends this same entry.
- **Change:** dedicated owner (sole SPSC producer), per-process registration scope,
  unregister/destroy/join order, DEVNOTIFY arrival/removal, per-device held table,
  typematic-MAKE to `Repeat`, drop-newest + count, epoch+reset on removal/session/
  RDP/overflow (agreed with presentation held-bitmap/epoch), secure-desktop
  suspend+clear+hide, RDP revalidation + cursor rebase, lease-governed sessions,
  elevated behavior as live gate (no UIPI block claim, no elevation), no-text-API/
  no-persistent-identifier rule, `GetCursorPos`-failure-hide + `follow_speed`-
  unsupported honesty (never scaling no-op).
- **Worker:** Good (Win32 input specialist).
- **Tests:** per-fixture canonical codes/kinds/unknown-ignored (standard/E0/E1/
  E1-Pause/PrintScreen/L-R/numpad/typematic/media-ignored) + overflow/reset/removal/
  single-producer/bounded-join/startup-failure cases; SPSC preservation.
- **Acceptance:** fixtures green; live typing across ordinary apps + keypad +
  extended modifiers, elevated-window behavior recorded without elevation change,
  lock/UAC/RDP/session transitions suspend+hide+clear, multi-keyboard first-held/
  last-release, no keys in logs/IPC, invalid-cursor hides. **Dependencies:** Phase 4.
- **Rollback:** revert Phase-5 patch. **Risks:** multi-byte/firmware anomalies
  (fixtures + capability-gated Fn).

### Phase 6: Windows control, tray, entry, persistence, lease

- **Goal:** runnable Windows engine ownership: entry/quit/owner-loop, pipe control +
  CLI parity, tray, child supervision, persistence + lease.
- **Files:** NEW `src/control_types.hpp`, `src/tray_types.hpp`,
  NEW `platform/windows/{control_service_win,tray_service_win,win_security}.hpp/.cpp`,
  NEW `platform/windows/{main_win,cli_win,owner_lease_win}.hpp/.cpp`
  (entry/quit/control-owner-loop/child-supervisor/CLI-client/lease), reusing the
  Phase-2 `platform/windows/settings_store_win` writer (no duplicate saver);
  NEW `tests/control_pipe_test.cpp` + tray/lease/saver fixtures.
- **Change:** Windows entry acquires lease + endpoint before capture/audio (never
  run-deaf-without-control); quit acks then owner-thread shutdown; control owner
  loop serializes validation/selection/notify on existing lifecycle/profile mutexes
  (active/requested internal, no revisioned protocol); CLI client implements every
  verb with Linux parity (toggle/on/off/volume absolute + `+N/-N` read-then-set/
  width/tone/profile/profiles/visualizer on-off/position/dismiss/speed-Unsupported/
  status/quit/help; exits 0/1/2/64; 2 s-class timeouts); persistence snapshot +
  generations + ~500 ms coalesce + confirm-then-clear integration + final-save
  before lease release, using the Phase-2 `settings_store_win` writer; no second
  saver. Lease per §6.3/§6.7 with error taxonomy; pipe +
  mutual auth per §6.3; tray V4 per §6.4; viz spawner/sender/job/epoch per §7/§12-8
  interface (supervision owned here, rendering owned in Phase 8).
- **Worker:** Good (security and IPC).
- **Tests:** lease contention (second session closed, crash releases, stale never
  blocks, ACL/reparse taxonomy); pipe NULL-default-SD rejection (no Everyone/
  anonymous read), explicit-individual-rights-only (no blanket `GENERIC_WRITE`),
  remote/cross-user/cross-logon denial, Logon-SID via `TokenGroups`
  `SE_GROUP_LOGON_ID` (no `TokenLogonSid` enumerant), image/token checks with
  SQOS-identification/impersonation-policy consistency and fail-closed mutual auth
  (same-user process is authenticated token, never trusted binary), initial-only
  `FIRST_PIPE_INSTANCE` + first-guard-until-shutdown (subsequent owned instances
  without first-flag) + pre-startup + relisten squat, malformed Hello,
  no-dispatch-after-failure; framing fuzz (fragmented/truncated/unknown/oversize pre-allocation);
  range + profile-error equivalence; every-verb CLI parity; snapshot coherence (old
  save never clears newer dirty); crash-injected temp/replace matrix; inheritance
  negatives (no inherited engine server/lease/audio/job handles; settings opens its
  own authenticated control client, renderer receives only its private read end);
  sender-cancel/job/orphan/orderly-stop cases; tray snapshot/DPI/Explorer cases.
- **Acceptance:** control/CLI/lease/saver/child fixtures green; absolute-path
  settings launch and authenticated Quit verified using process fixtures; live
  tray/Explorer and second-session diagnostics observed. GTK application parity
  is Phase 7, not a circular Phase-6 dependency. **Dependencies:** Phase 5.
- **Rollback:** remove only this phase's adapters/registration, preserving the
  Phase-5 headless entry and user data. **Risks:** squat/auth/relisten lifetime.

### Phase 7: Windows settings UI adapter (concurrency and transport, not just plumbing)

- **Goal:** `takt-settings` on Windows with full parity + proven GTK route.
- **Files:** NEW `ui/{client_transport,autostart_client}.hpp`,
  `ui/client_transport_{gdbus,win}.cpp`, `ui/autostart_client_{linux,win}.cpp`;
  migrate existing `kbus_client.*`, `systemctl.*`, UI app/tab/control callsites and
  fake-service tests to the selected seam. Remove obsolete implementations; no aliases.
- **Change:** async authenticated pipe client (Hello + mutual probe, framed
  request/response + timeouts, change-notify refresh, availability up/down,
  pending-action outcomes) marshaled to GTK main context; request generation/
  lifetime guards internal (cover `kbus_client.cpp:38-59` raw-`self` edge);
  cancel-on-destroy without use-after-free; bounded cancelable reads/writes
  (overlapped preferred; `CancelSynchronousIo` races documented if sync);
  fragmented/truncated/unknown/oversize rejected pre-dispatch; offline
  unavailable card (never silent stale); autostart adapter with explicit
  registered/enabled/error/policy states (never error-as-off); every existing
  control supported with Linux semantics; `follow_speed` explicit `Unsupported`
  (disabled control + explanatory text + `Unsupported` CLI/control result; never
  scale coords, never silent no-op; future spring setting must not hijack name).
- **Worker:** Good (concurrency and UI transport; Fast plumbing alone insufficient).
- **Tests:** fake control-only engine async/error/reconnect/final-flush; cancel/
  disconnect/close lifetime; offline card; every-control parity; throttle
  (33 ms + final-drag + 60 ms trailing + no-feedback-during-refresh) preserved.
- **Acceptance:** headless green + GTK-route proof on the chosen pinned source-built
  gvsbuild stack (commit/tag pinned; coherent MSVC x64 same-CRT; NOT the untended
  CI ZIP — a route exists, proof remains owed): bundled themes/icons/compiled
  schemas/fonts, AccessKit in distributed binaries (Rust toolchain build-only a11y
  dependency, not app framework), clean-machine launch, 100/125/150/200% + mixed
  DPI + text scaling + small areas, Narrator/keyboard on pill/pad/tiles with
  roles/values/ranges/selection + numeric equivalents + visible focus, or
  gate-failed report with full native parity mapping before any native selection.
  **Dependencies:** Phase 6. **Rollback:** revert Phase-7 patch (Linux
  GDBus path untouched). **Risks:** lifetime/offline/a11y/packaging gaps (gates above).

### Phase 8: Windows visualizer host (shared extraction first, then Win host; one phase, substeps)

- **Goal:** identical visuals + correct windowing/DPI/click-through/lifecycle.
- **Files:** NEW `visualizer/viz_render_cairo.hpp/.cpp`,
  NEW `visualizer/viz_app_win.cpp`; adapt existing `visualizer/viz_app.cpp`,
  `visualizer_service.*`, selected host build targets, and presentation tests.
- **Change (8a shared):** extract draw/shear routines to `viz_render_cairo`;
  prove Linux host same-output (rest-compare allowing renderer AA differences,
  never byte-identical cross-renderer). **(8b Win host):** layered HWND per §6.5;
  three coordinate spaces (desktop physical signed incl negative origins /
  monitor-local DIPs `(C-O)/(dpi/96)` with work-area origin / padded HWND/render
  pixels with floor/ceil + desktop-origin shift + draw-origin padding); cursor-
  monitor selection (`MonitorFromPoint`), `rcMonitor` vs `rcWork`, union for
  discovery only; follow selects cursor monitor while visible, fixed uses
  foreground-monitor-on-show then stays; silhouette (+shadow allowance) confined,
  undersized scales uniformly; PMv2 manifest before HWND, same-DPI-context calls,
  `WM_DPICHANGED` suggested-rect honored then one recomputation (never recursive
  fight), hidden-HWND pre-placement to chosen output (never cached-primary DPI),
  switch preserves desktop position + rebases model + resets velocity/tilt (never
  old-local velocity as new-DPI units); unplug/RDP/resize invalidate + rebase/snap.
  Private channel + sender + epoch/reset/held-resync per §7 (config-before-keys,
  single writer, byte-stream framing, EOF hides, incomplete-at-EOF invalid, ordinary
  monitor crossing is NOT a key reset, suspend/removal/overflow epoch clears without
  fake sounds); requested-vs-actual status without raw keys/coords; no input/IPC/
  clock/graphics in audio callback. Visibility: motion extends dismiss only while
  visible AND absolute changed (stationary poll never extends; motion never shows
  hidden); `GetCursorPos` failure/desktop-disconnect suspends/hides till valid
  same-session sample; no activation/focus/taskbar/Alt-Tab/capture/registration in
  renderer; manual opaque-keycap+shadow click-through pass required
  (`HTTRANSPARENT` same-thread limit understood); no permanent fullscreen HWND;
  fullscreen/exclusive/flip/MPO/protected/anti-cheat may hide (documented).
- **Worker:** Good (presentation + Win32 graphics).
- **Tests:** shared-math regression + negative-origin/gap/tiny-area/shear-extent/
  scale-conversion cases; channel (config-first, split/combined reads, invalid/
  incomplete, repeat suppression, EOF, backpressure lost-Up epoch-reset, shutdown
  during waits, removal/suspend, handle/job cleanup, no public key endpoint);
  offscreen Cairo exact-frame (transparent-zero, premult edges, no opaque rect,
  shadow, opacity-once, shear corners, margin, grayscale glyphs); live overlay
  (opaque-hit clicks/drag/wheel through separate-process app, no focus change,
  no Alt-Tab/taskbar, warp offsets, stationary dismiss, two-keyboard holds,
  negative/mixed-scale seams, unplug/RDP/work-area, no lingering timer/HWND).
- **Acceptance:** fixtures + offscreen green; live overlay/DPI/fullscreen matrix
  green; Linux appearance preserved. **Dependencies:** Phase 7. **Rollback:** revert
  Phase-8 patch (shared extraction + Win host together). **Risks:** DPI/placement/
  hit-test/fullscreen surprises (matrix above).

### Phase 9: Packaging and installer pipeline

- **Goal:** clean-machine ZIP proof then per-user installer with data-safe lifecycle.
- **Files:** NEW `packaging/windows/takt.iss`; NEW `scripts/fetch-mechvibes-packs.ps1`
  (pack-fetch/import equivalent ONLY); CPack ZIP config (no PowerShell installer).
- **Change:** ZIP bundle (exes + proven DLLs + assets) with per-user state;
  Inno per-user install (`LocalAppData\Programs\Takt`, Start Menu settings shortcut,
  optional HKCU Run, own uninstall/upgrade; orderly Quit, lease-refuse-never-kill,
  preserve settings/packs default, remove only owned entries unless explicit data
  removal); pack PS script mirrors shell fetch/import with explicit destination +
  completed-dir-atomic + no silent overwrite; licensing/CRT/assets/fonts/schemas/
  startup-opt-in/clean-machine/upgrade/uninstall/user-data gates.
- **Worker:** Fast (packaging; installer choice needs no new dependency for planning).
- **Tests:** clean-install/upgrade/uninstall on clean Win10 22H2 + Win11 (ZIP runs
  without MSYS2/dev PATH; installer sets up and cleanly removes; upgrade preserves
  data; downgrade/lease-held paths refuse safely).
- **Acceptance:** clean-machine ZIP + per-user upgrade preserving data + opt-in Run
  lifecycle incl policy-disabled honesty; license gate still blocks external sharing.
  **Dependencies:** Phase 8. **Rollback:** revert installer/pack-script patch +
  remove registration (never delete user data on rollback). **Risks:** AV
  false-positives on unsigned installer (report, not bypass); missing DLL/schema/
  font on clean machine (gate).

### Phase 10: Cross-platform hardening and release verification (implementers harden, director verifies)

- **Goal:** close every live gate; dual-matrix green; docs reflect evidence.
- **Files:** `.github/workflows/ci.yml` (full dual matrix), `HANDOFF.md`/`README.md`
  updates reflecting observed evidence only, phase-local config/startup fixes.
- **Change:** Good-worker hardening across input/audio/control/tray/viz/startup/
  paths (no new architecture); director verifies, does not perform the edit work.
  Rollback is phase-local patch/config/new-startup revert (never `git reset`, never
  delete user data); "Phase 10 merely docs" is false.
- **Worker:** Good hardening implementers; director/verifier accepts.
- **Tests:** full CI (§10) + all Tier-1..3 fixtures + live matrix (§9): real typing/
  hearing on Win10 22H2 + Win11, UAC/secure-desktop/lock/RDP limits, WASAPI recovery,
  mixed-DPI/Narrator/focus/fullscreen, Arch regression (Release/ASAN/TSAN-16/profile).
- **Acceptance:** zero Linux regressions; Windows functional parity with measured
  evidence; every risk with live gate closed or explicitly deferred with reason.
  **Dependencies:** Phase 9. **Rollback:** revert Phase-10-local changes only.
- **Risks:** toolchain drift, hardware coverage gaps (record, do not claim).

---

## 13. Risk register

| ID | Concrete failure (source-exact) | Mitigation | Behavioral evidence (no grep-regression, no blanket claims) |
|---|---|---|---|
| RSK-01 | Key identity retained/logged (`audio_boundary.hpp:34,48-49`, `audio_boundary.cpp:245`, `main.cpp:315`, tests `:81,95`; persistent journal risk) | Phase-0 delete at all 5 sites + layout update; aggregates only; never into portable counters/status/logs/IPC/crash | Negative status/log/control behavior shows aggregates only; no key bytes in frames/diagnostics |
| RSK-02 | WASAPI underrun/glitch (preemption, wrong period/chunk, uninitialized tail) | MMCSS `Audio`, event waits, once-per-wake 32-budget, `<=4096` chunks, full-byte init/release, finite capacity bound, prefill, recovery (no rewind/replay) | Output-memory fixtures + live load/coexistence hearing with measured misses (not counters alone) |
| RSK-03 | Elevated-app capture unknown; secure-desktop/RDP/session transitions | No UIPI-block claim; live gate standard-vs-elevated (change nothing); secure desktop suspend+clear+hide; RDP revalidation + rebase; lease fail-closed | Recorded standard/elevated behavior + transition suspend/hide/clear + revalidation |
| RSK-04 | Pipe squat / cross-user/logon/remote access (NULL-default grants Everyone+anonymous [M3]) | Explicit DACL with Logon SID from `TokenGroups` `SE_GROUP_LOGON_ID` (no `TokenLogonSid` enumerant); explicit individual client rights only (never blanket `GENERIC_WRITE` — it carries `FILE_CREATE_PIPE_INSTANCE` [M3]); initial-only `FIRST_PIPE_INSTANCE` with first-guard-until-shutdown; `REJECT_REMOTE`; SQOS-identification/impersonation-consistent fail-closed mutual token/image auth (same-user = authenticated token, never trusted binary); Hello/impersonate/revert discipline | NULL-default rejection, no-`GENERIC_WRITE`, `SE_GROUP_LOGON_ID` retrieval, first-only + guard-until-shutdown + relisten-squat, cross-user/logon/remote denial, malformed-Hello no-dispatch fixtures |
| RSK-05 | Overlay clicks/focus theft (incl opaque keycaps + shadow) | Layered `TRANSPARENT+NOACTIVATE+TOOLWINDOW`, no capture/registration, small HWND, hide-while-idle | Manual opaque-hit pass through separate-process app + no-focus/Alt-Tab/taskbar evidence |
| RSK-06 | `GetCursorPos` stale/failure during transitions | Return-checked; failure suspends/hides till valid same-session sample; stationary never extends; motion never shows hidden | Invalid-sample hide/suspend + stationary-dismiss fixtures + live UAC/lock/RDP |
| RSK-07 | Pack traversal/ADS/reparse escape (`sound_pack.cpp:164-180` POSIX-only) | Reject rooted/drive-relative/UNC/device/extended + ADS colons + NUL/controls + trailing-dot/space surprises + reserved names; canonical containment incl junctions/symlinks/reparse; legit relative paths allowed; TOCTOU stated limit | Hostile-name matrix at both decoder sites incl ADS/junction/UNC/device/reserved/malformed-UTF-8/case-collision |
| RSK-08 | Mixed-DPI placement/distortion | PMv2, same-context calls, `WM_DPICHANGED`+suggested-rect+pre-placement, three-space transform, negative-origin/gap/tiny-area handling | Mixed-DPI + negative-origin + gap + hotplug/RDP fixtures + live multi-monitor |
| RSK-09 | GTK/CRT/DLL/schema/font bundling failure | Pinned source-built gvsbuild stack (official GTK Windows page endorses gvsbuild for VS; README https://github.com/wingtk/gvsbuild: GTK3+4 supported but CI ZIPs UNTESTED/no timely security updates → own build for distribution); same-CRT closure; bundled themes/icons/schemas/fonts; AccessKit in binaries (Rust build-only a11y dep) | Clean-machine launch + DPI + Narrator/keyboard on actual widgets (route exists; proof owed — neither "no route" nor untended-ZIP accepted) |
| RSK-10 | Bank/tone lifetime misuse (timeout-as-error, early free, merged reclamation, order change) | Timeout-not-error + prune-after-ack/stop-join-sync-adoption; tone prune-before-active; keep adoption order; active/requested internal; precise restart cleanup | Stopped-swap/concurrent-ack/timeout-retain/restart-after-failure cases + TSAN + live profile-switch-while-typing |
| RSK-11 | Stale audio replay after outage; control-thread drain; fabricated Ups | Lifecycle gate + input-owner suppression (viz tap independent) + same-consumer drain after ack + no-overlap voice/filter reset + prefill/start reopen | No-stale-burst after reconnect/sleep/resume; no second consumer/drain |
| RSK-12 | Settings save loss / lease contention misdiagnosis | Snapshot + generations + coalesce + confirm-then-clear + `ReplaceFileW` matrix + last-good preservation; lease taxonomy (sharing vs ACL/reparse/IO) | Crash-injected save matrix + old-never-clears-new + final-before-lease + two-session diagnostic |

[M3]: https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights

Blockers (must resolve before release): Windows toolchain, pinned source-built gvsbuild
proof (route chosen; clean-machine/assets/a11y/DPI evidence still owed),
license resolution, live hardware matrix. Accepted limits (documented, not fixed):
malicious same-logon code outside pipe/lease isolation; admins/SYSTEM; compromised
engine/renderer; TOCTOU until handle-based reads; same-user pack races; SPN/shadow
details per live evidence.

---

## 14. Decisions requiring ADRs

- **ADR-001 Single repo, compile-time adapters.** Vs fork/greenfield. Avoids DSP/pack
  duplication; needs CMake discipline. Evidence: `takt_core` on GCC + MSVC.
- **ADR-002 `takt::input_code` same-numeric ABI.** Vs VK/HID-dense/arbitrary enum.
  Zero Linux translation; Windows maps to existing values. Evidence: throwaway parity
  + functional tests (no permanent copy-only tests).
- **ADR-003 In-process Raw Input (scan+E0/E1).** Vs service/hook/driver/text-APIs/
  VK-only. No elevation, no hook lag, preserves physical distinctions with stated
  Pause/PrintScreen/Fn/media limits. Evidence: canonical decode + live typing gates.
- **ADR-004 WASAPI event-shared (compat + conditional `IAudioClient3`).** Vs
  exclusive/DirectSound/waveOut/XAudio2-engine/Graph/miniaudio/PortAudio/SDL3/ASIO.
  Coexistence + narrowest port with measured fallback. Evidence: output-memory
  fixtures + live hearing/coexistence/load/recovery.
- **ADR-005 Logon-SID pipe + mutual auth + framed protocol.** Vs D-Bus port/
  `WM_COPYDATA`/`ncalrpc`/COM/AF_UNIX-without-auth/TCP/mutex-alone/integrity-RID/
  raw-structs/JSON-RPC. Session isolation + small auditable surface with accurate
  same-user limits (explicit individual rights only, initial-only first-instance
  with guard-until-shutdown, `SE_GROUP_LOGON_ID` retrieval, fail-closed mutual
  auth). Evidence: auth/framing/parity fixtures.
- **ADR-006 Win32 layered + Cairo shear reuse.** Vs Direct2D/Composition/WARP/new
  engine. Identical visuals without second graphics stack. Evidence: offscreen
  exact-frame + opaque-hit + live overlay/DPI/fullscreen matrix.
- **ADR-007 ZIP proof then per-user Inno.** Vs MSIX/WiX/Store/PowerShell-installer.
  Zero-install proof then elevation-free install without signing blocker. Evidence:
  clean-machine ZIP + data-preserving upgrade/uninstall.

---

## 15. First implementation slice — key identity only

**Non-goals for this slice:** no audio/input behavior change, no wire change,
`inputd_main.cpp`/`libinput_loader.hpp`/`input_capture.hpp` Linux-macro or
capture/helper privilege/process change (the single behavior-neutral
`input_capture.cpp` token qualification below is the only capture-file edit), no
mixer/pack/viz algorithm change, no `KEY_*` mirrors, no dense/HID renumber, no
permanent copy-only tests, no Linux-header residue in shared headers, no aliases or
shims for removed predicate/count names, no build-system overhaul beyond compiling
touched TUs.

**Exact source set:** NEW `src/key_codes.hpp` (distinct `namespace takt::input_code`,
same evdev numerics; e.g. `A=30/Space=57/MouseLeft=272/MouseRight=273/
MouseMiddle=274/Fn=464/KpEqual=117`, `KeyboardCodeLimit=256/KeyCodeCount=465`,
`is_pointer_button`/`is_supported`, no Linux include; this is not the full inventory —
every key referenced by migrated files must exist); edit `src/key_event.hpp` (include
swap + predicates), `src/key_layout.hpp` (macro swap), `src/sample_mixer.hpp/.cpp`
(`KeyCodeCount` + fallback keys), `src/sound_pack.cpp` (`map_mechvibes_code`),
`src/visualizer/viz_layout.hpp` (62-key table), `src/input_capture.cpp` (one-token
`kKeyboardCodeLimit` → `input_code::KeyboardCodeLimit`), `src/pointer_input.hpp`
(`BTN_MIDDLE` → `input_code::MouseMiddle`, `is_pointer_button_code` →
`input_code::is_pointer_button`; keep this helper free of Linux headers), and
`tools/catalog_mapping_render_audit.cpp` (`kKeyCodeCount`/predicate and expected-key
constants migrate to same-numeric `input_code::*`), `tools/native_wav_audit.cpp`
(`loaded->press[KEY_A]` and optional `loaded->press[KEY_SPACE]` migrate without
changing the A/Space audit groups), and `tools/sound_fidelity_probe.cpp` (all 25
named `{label, code}` pairs migrate to same-numeric `input_code::*`, retaining each
existing label, code, and order). Both tools include `key_event.hpp` and currently
consume its transitive Linux key macros. Explicit non-changes:
`src/inputd_main.cpp`, `src/input_capture.hpp`, `src/libinput_loader.hpp` keep Linux
macros; the Linux-only `tests/fake_inputd.cpp` fixture keeps its Linux macros too;
capture/helper privileges and wire/process logic remain unchanged. The
`input_capture.cpp` constant qualification is the one expected edit there.
`input_wire::Message` 16-byte and `VizMessage` 8-byte numeric ABIs remain unchanged;
`KEY_FN` viz-filter (`code<256`) unchanged.

**Changed shared tests:** `tests/key_event_test.cpp`, `tests/sample_mixer_test.cpp`,
`tests/sound_pack_test.cpp`, `tests/visualizer_test.cpp`,
`tests/native_catalog_audio_policy_test.cpp`, `tests/pointer_input_test.cpp`: migrate
Linux macro includes/usages to same-numeric `input_code::*`. Preserve the pointer test's
unsupported BTN_SIDE (275) and `0x10000u + MouseLeft` overflow cases without inventing
MouseSide support; preserve the key-event negative BTN_SIDE (275) expectation without
speculative API/constants or duplicate rows.
Run existing `input_capture_test` unchanged to pin fd-3 and Fn/button tap behavior.
Temporary parity TU belongs under `build/`, is compiled against Linux macros, and
is deleted after proof; no permanent copy-only test target or CMake restructure.
**Acceptance:** all applicable Linux Release/sanitizer tests and all profiles available
on the verification host pass; no old predicate/count names or aliases remain in the
migrated TUs. Compare deterministic mixed/rendered output with the pre-refactor
fixture; retain ABI and privileged/helper behavior (the `input_capture.cpp` diff is
the one behavior-neutral token qualification). Recheck any affected live surface with
user evidence, not unit-test PASS alone. Windows proof here is header compilation only.

**Verification commands (run by director afterwards, not here):**

```sh
cmake --build build/integ-rel && ctest --test-dir build/integ-rel --output-on-failure
./build/integ-rel/takt --check-profiles
# Run the existing ASAN/UBSAN and TSAN recipes in AGENTS.md §2; keep its four exclusions.
# MSVC: compile a temporary TU including key_codes/key_event/key_layout/viz_layout
# using the pinned toolchain's C++23 mode; no Windows application behavior is claimed.
```


**Worker handoff:** Fast worker implements the file list above with zero behavior
delta; Good worker reviews domain modeling + RT-adjacency (no DSP change to review
beyond callsite values). Deliverable is a phase-local patch for director verification;
rollback is revert of that patch. Phase 0 privacy removal is a separate prerequisite
patch (5 sites incl static-assert/layout update, aggregates retained) and must land
first. After director verifies Phase 0 + Phase 1, proceed to Phase 2 per §12.
