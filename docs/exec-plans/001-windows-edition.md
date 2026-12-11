# TAKT Windows edition — implementation plan

## Context
TAKT (C++23 keyboard-typing-sound app) runs on CachyOS/Arch. The user wants a **Windows edition**
for their own Windows 10 22H2 x64 PC, installed with a `.exe` installer. It must have full feature
parity: sounds, tray, Settings window, and the pop-up keyboard (visualizer). The **Linux edition stays
frozen**. The new code lives in a new top-level `windows/` folder, and the output is a second package
(Windows installer) next to the existing Arch package. The user also asked for ADRs and a glossary.
The user is a sophomore, so docs aimed at them should use plain language.

This plan replaces the heavier `docs/023-cross-platform-architecture-plan.md` for the Windows
edition. It keeps 023's core choices (Raw Input, WASAPI shared, Win32 tray, Cairo drawing,
`%LOCALAPPDATA%\takt`, HKCU Run) and drops the hardening that only a public or hostile-environment
release would need. The pending Linux Phase 0 privacy patch (`build/wt/LunaPrivacyPhaseZero.patch`)
stays out of scope because Linux is frozen. The Windows edition never has the `last_code` field in
the first place.

## User decisions (grilling log — all settled)
- Personal use only; per-user `.exe` installer; uninstall asks "Also delete my settings and sound
  packs?" (default **No**).
- Full parity in the first Windows release.
- Toolchain: **MSYS2 UCRT64 + GCC** (not MSVC/gvsbuild).
- `windows/` compiles portable `src/` files **unchanged**, using a shim `linux/input-event-codes.h`;
  it copies and adapts only files that must differ.
- Engine ↔ Settings/`takt ctl` IPC: **D-Bus via GLib/GIO** (same `org.takt.Control1`).
- Settings window: reuse the GTK4 `src/ui` code. The only sanctioned Linux-file edit: one
  `#ifdef _WIN32` in `src/ui/visualizer_tab.cpp` that hides the follow-speed slider.
- The user's 44 packs are baked into every installer.
- Audio follows Windows default-output switches.
- Overlay pops over fullscreen apps the same way Linux does (no extra auto-hide).
- **All** keyboards click; mouse buttons too, same as Linux, when a pack maps `BTN_LEFT/RIGHT/MIDDLE`.
- Overlay in fixed positions goes on the **monitor containing the mouse**; follow-cursor uses the
  real cursor.
- Terminal `takt ctl ...` works on Windows (installer adds `{app}\bin` to the user PATH).
- Tray: left-click toggles sound, right-click opens the menu, no middle-click quit, no wheel.
- No auto-restart after a crash. Errors go to `%LOCALAPPDATA%\takt\takt.log`, truncated at each start.
- Start at login: toggle, off by default (HKCU Run).
- Typing into elevated (admin) windows may be silent; TAKT never elevates.
- Live testing on this Windows PC and the user's CachyOS PC; no WSL.

## Approach

### 1. Glossary + ADRs (docs only)
Create root `GLOSSARY.md` (neither it nor `docs/adr/` exists). Use plain-language definitions with no
implementation details:
- **Engine**: the background program that hears keys and plays sounds.
- **Linux edition**: the existing CachyOS/Arch TAKT.
- **Windows edition**: the TAKT built from `windows/`.
- **Version**: a release number like 0.1.0 only. Never use it to mean "edition".
- **Package**: an installable file (Arch `.pkg.tar.zst`, Windows `takt-<ver>-windows-setup.exe`).
- **Input code**: the number identifying a physical key or mouse button, independent of keyboard
  layout.
- **Sound pack**: a folder of samples + config.
- **Profile**: a selectable sound pack, or the built-in default.
- **Visualizer**: the pop-up on-screen keyboard.
- **Control API**: settings/actions other programs may call; never carries keystrokes.
- **Tray**: the notification-area icon + menu.
- **Settings window**.
- **Input helper**: Linux-only privileged key reader.

Create `docs/adr/` with these files. Each one has Status/Context/Decision/Consequences and a
"rejected alternatives" line taken from the bullets:
- `0001-windows-edition-separate-folder.md`: `windows/` folder, Linux frozen, portable `src/`
  compiled unchanged via the shim header. Rejected: in-place adapters (doc 023), full copy.
- `0002-msys2-ucrt64-toolchain.md`: GCC + pacman packages. Rejected: MSVC + vcpkg/gvsbuild.
- `0003-dbus-via-glib-on-windows.md`: Control1 over GLib's Windows session bus. It's localhost-only
  and acceptable for a single-user PC; it carries settings only. Rejected: Logon-SID named pipe.
- `0004-in-process-raw-input.md`: no privileged helper on Windows; `RIDEV_INPUTSINK`; elevated
  windows may be silent. Rejected: low-level hooks, drivers, elevation.
- `0005-wasapi-shared-follow-default.md`: event-driven shared mode, follows the default device.
  Rejected: exclusive mode, third-party audio libraries.
- `0006-in-process-win32-cairo-overlay.md`: the overlay is a Win32 layered window on an engine
  thread, drawn with Cairo code copied from `viz_app.cpp`. Rejected: GTK4 overlay window, separate
  visualizer process.
- `0007-per-user-inno-installer-personal-packs.md`: Inno Setup with `PrivilegesRequired=lowest`;
  personal packs bundled; redistribution blocked by `packaging/arch/LICENSE-NOTICE` and unclear pack
  licenses.

Add one status line at the top of `docs/023-cross-platform-architecture-plan.md` and of
`docs/024-native-orchestration-prerequisites.md`: "Superseded for the Windows edition by
docs/adr/0001–0007 and docs/025-windows-edition.md."

### 2. Toolchain (user-run; may show UAC prompts)
Neither MSYS2 nor Inno Setup is installed. Verified: no `C:\msys64`; no `gcc`, `cmake`, `iscc`, or
`magick` on PATH; `winget` is present. Hand the user these exact commands and wait for their output:
```
winget install --id MSYS2.MSYS2 -e
winget install --id JRSoftware.InnoSetup -e
# then in "MSYS2 UCRT64" shell:
pacman -Syu   # repeat until no updates
pacman -S --needed rsync mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,gtk4,libsndfile,libsamplerate,nlohmann-json,cairo,ntldd,librsvg,imagemagick}
```
Every later build command runs in the MSYS2 UCRT64 shell from the repo root.

### 3. Build skeleton, shim, reused core, reused tests
- `windows/compat/linux/input-event-codes.h`: a verbatim copy of the kernel uapi header
  (`https://raw.githubusercontent.com/torvalds/linux/master/include/uapi/linux/input-event-codes.h`,
  license `GPL-2.0 WITH Linux-syscall-note`; constants only). This directory goes first on the
  include path, so `src/key_event.hpp`, `src/key_layout.hpp`, `src/visualizer/viz_layout.hpp`,
  `src/sample_mixer.cpp`, and `src/sound_pack.cpp` compile untouched.
- `windows/CMakeLists.txt`: a standalone project, `project(takt_windows LANGUAGES C CXX RC)`,
  configured with `cmake -S windows -B build/win-rel -G Ninja`. Copy the root `CMakeLists.txt`
  conventions: C++23, `-Wall -Wextra`, `-UNDEBUG` on tests, mirror the root's per-test properties
  (ENVIRONMENT/WORKING_DIRECTORY) for reused tests.
  - Declare these `pkg_check_modules(... REQUIRED IMPORTED_TARGET ...)`: `SNDFILE sndfile`,
    `SAMPLERATE samplerate`, `GIO gio-2.0`, `GLIB glib-2.0`, `CAIRO cairo`, `GTK4 gtk4`. Also
    `find_package(nlohmann_json 3 REQUIRED)`.
  - `takt_win_core` STATIC: `../src/sample_mixer.cpp`, `../src/sound_pack.cpp`,
    `settings_win.cpp`, `win_env.cpp`. PUBLIC include dirs in this order: `compat` (BEFORE),
    `${CMAKE_CURRENT_LIST_DIR}`, `../src`. PUBLIC links: `PkgConfig::SNDFILE`,
    `PkgConfig::SAMPLERATE`, `nlohmann_json::nlohmann_json`, `shell32`, `ole32`.
  - Cache variables `TAKT_WIN_ENGINE_RC` (= `res/takt_engine.rc`) and `TAKT_WIN_APP_RC`
    (= `res/takt_app.rc`).
  - `function(takt_win_test name)` takes the remaining args as sources. It builds an executable
    with `-UNDEBUG`, links `takt_win_core`, and calls `add_test`.
  - Last lines: `foreach(part audio input overlay settings_ui engine)` +
    `include(${CMAKE_CURRENT_LIST_DIR}/cmake/${part}.cmake OPTIONAL)` + `endforeach()`.
  - Each later slice owns exactly one `windows/cmake/<part>.cmake`, so parallel patches never touch
    the same CMake file.
  - Executables are defined in `engine.cmake` (`takt`, `takt_cli`) and `settings_ui.cmake`
    (`takt-settings`). Never link `PkgConfig::GTK4` into `takt`/`takt_cli`.
- `windows/res/takt_engine.manifest`: `activeCodePage` `UTF-8` + `dpiAwareness` `PerMonitorV2`.
  `windows/res/takt_app.manifest`: `activeCodePage` `UTF-8` only. `takt_engine.rc` and
  `takt_app.rc` each embed their manifest as `1 RT_MANIFEST` plus icon `1 ICON "takt.ico"`.
  The UTF-8 code page lets narrow-path calls in the reused `sound_pack.cpp`/libsndfile accept
  non-ASCII paths.
  - If linking fails with a duplicate manifest resource from MinGW's default manifest, fix it
    inside `windows/CMakeLists.txt`/`windows/res/` only, and record the fix in the slice report.
  - Generate `windows/res/takt.ico` once from `assets/icons/takt.svg` (`rsvg-convert -w N` for
    N = 16/32/48/256, then `magick` the PNGs into `takt.ico`) and keep it in the tree.
- Reused tests, registered unchanged from `../tests/`: `event_transport_test`, `key_event_test`,
  `visualizer_test`, `sample_mixer_test`, `sound_pack_test`, `native_catalog_audio_policy_test`,
  `settings_logic_test`, `pointer_input_test`. If one fails to compile only because of a POSIX call
  (e.g. `unistd.h` usage in `sample_mixer_test`/`sound_pack_test`), drop it from the Windows list
  and record the name and reason in the slice report. Never edit it.
- Checkpoint: `cmake --build build/win-rel && ctest --test-dir build/win-rel --output-on-failure` is
  green before step 4.

### 4. Windows environment + persistence (`windows/win_env.{hpp,cpp}`, `windows/settings_win.cpp`)
- `windows/win_env.hpp`, namespace `takt::win`:
  - `std::filesystem::path exe_dir();` — `GetModuleFileNameW` with a growing buffer.
  - `std::expected<std::filesystem::path, std::string> local_app_data_dir();` — returns
    `<FOLDERID_LocalAppData>\takt`, not created.
  - `std::expected<void, std::string> setup_windows_env(bool log_to_file);` — called first by every
    Windows `main`. It performs these steps, in this order:
  - Set the current directory to the exe's directory (`{app}\bin`).
  - Set `TAKT_ASSET_DIR=<exe dir>\..\share\takt\assets`, which `src/paths.hpp` reads unchanged.
  - Set `XDG_DATA_HOME=<FOLDERID_LocalAppData>` so `src/sound_pack.cpp:605-626` `list_packs()` scans
    `%LOCALAPPDATA%\takt\packs`.
  - Set `XDG_DATA_DIRS=..\share`. It must be relative because `list_packs` splits on `:`; this scans
    the bundled `{app}\share\takt\packs`.
  - If `log_to_file`, create `%LOCALAPPDATA%\takt` and `_wfreopen` stderr to `takt.log` (mode
    `"w"`).
  - Use `SHGetKnownFolderPath` + `CoTaskMemFree`; on failure, return `std::expected` error and the
    caller exits 1 with a message.
- `windows/settings_win.cpp` implements the unchanged `src/settings.hpp`. Copy the parser/serializer
  from `src/settings.cpp`; replace only:
  - `default_settings_path()` → `local_app_data_dir() / "settings.ini"`. If that fails, return an
    empty path; `load_settings` then yields defaults, and `save_settings` returns an error for an
    empty path.
  - `save_settings`: create the directory; write a same-directory temp file
    `settings.ini.tmp-<pid>` with `CreateFileW(CREATE_NEW)`; checked full `WriteFile`;
    `FlushFileBuffers`; close; `MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING |
    MOVEFILE_WRITE_THROUGH)`. On any failure, delete the temp file and return `std::unexpected`.
    The old file stays intact.
- New test `windows/tests/settings_win_test.cpp`: load of a missing file gives defaults; save then
  load round-trips every field; a second save replaces the first; a path containing `ä` round-trips.

### 5. Audio (`windows/audio_boundary.{hpp,cpp}`)
- Same public API as `src/audio_boundary.hpp:65-109` (ctor, `start(KeyEventTransport&)`, `stop`,
  `counters`, setters/getters, `swap_bank`, `retired_bank_count`). `AudioBoundaryCounters` is copied
  **without `last_code`**.
- Copy the bank swap/retire logic and the `process()` drain/mix body from `src/audio_boundary.cpp`
  (`kMaxEventsPerCallback = 32`, ≤4096-frame chunks).
- WASAPI shared, event-driven, on one owner thread. Setup:
  - COM MTA; default `eRender`/`eConsole` endpoint; `IAudioClient::Initialize(SHARED,
    EVENTCALLBACK | AUTOCONVERTPCM | SRC_DEFAULT_QUALITY, 0, 0, 48 kHz stereo float32)`;
    `SetEventHandle`; prefill silence; `Start`; `AvSetMmThreadCharacteristicsW(L"Audio")`.
  - Loop: `WaitForMultipleObjects{stop, device_changed, audio}` (stop first).
  - Audio wake: `GetCurrentPadding` → `GetBuffer(avail)` → drain ≤32 events once → mix → write every
    frame → `ReleaseBuffer`.
- Default-device follow: an `IMMNotificationClient::OnDefaultDeviceChanged(eRender, eConsole)` that
  only calls `SetEvent(device_changed)`.
- Reinit path, on that event or any `AUDCLNT_E_DEVICE_INVALIDATED`: Stop/Release, reopen the default
  endpoint, prefill, Start. If no device exists, retry every 1000 ms by waiting on the stop event
  with a timeout.
- RT rule: the drain + mix span allocates nothing and takes no locks or exceptions. WASAPI calls are
  the only syscalls.
- Add `// ponytail: default shared period (~10 ms); IAudioClient3 low-latency path if latency is
  audible`.

### 6. Input (`windows/input_capture.{hpp,cpp}`, `windows/scancode_map.hpp`)
- `scancode_map.hpp`: `constexpr std::optional<uint16_t> to_input_code(uint16_t make, bool e0)`.
  - Non-E0 `make` 1..88 → the same number (evdev == PC set-1 there).
  - E0 table: `1C→KEY_KPENTER`, `1D→KEY_RIGHTCTRL`, `35→KEY_KPSLASH`, `37→KEY_SYSRQ`,
    `38→KEY_RIGHTALT`, `47→KEY_HOME`, `48→KEY_UP`, `49→KEY_PAGEUP`, `4B→KEY_LEFT`, `4D→KEY_RIGHT`,
    `4F→KEY_END`, `50→KEY_DOWN`, `51→KEY_PAGEDOWN`, `52→KEY_INSERT`, `53→KEY_DELETE`,
    `5B→KEY_LEFTMETA`, `5C→KEY_RIGHTMETA`, `5D→KEY_COMPOSE`.
  - Everything else → `nullopt` (fake shifts E0 2A/E0 36, media keys, F13+, JIS keys ignored).
  - Pause: `RAWKEYBOARD.VKey == VK_PAUSE` → `KEY_PAUSE`; skip the E1-flagged 0x1D record.
  - Test `windows/tests/scancode_map_test.cpp`: A, Esc, F12, keypad Enter vs Enter, right vs left
    Ctrl/Alt, arrows vs keypad arrows, fake shift ignored, Pause.
- `InputCapture` API: `start(KeyEventTransport&)`, `stop()`, `connected()`,
  `set_visualizer_transport(KeyEventTransport*)`. There is no motion tap; the overlay uses
  `GetCursorPos`.
- Thread: owns an `HWND_MESSAGE` window; `RegisterRawInputDevices` keyboard (usage 1/6) + mouse
  (1/2) with `RIDEV_INPUTSINK | RIDEV_DEVNOTIFY`; also `WTSRegisterSessionNotification`.
- `WM_INPUT` → `GetRawInputData`.
  - Keyboard: map; held set keyed by `(hDevice, code)`. A make while held → `Repeat`, a make
    otherwise → `Down`, a break → `Up` (`RI_KEY_BREAK`).
  - Mouse: `RI_MOUSE_{LEFT,RIGHT,MIDDLE}_BUTTON_{DOWN,UP}` → `BTN_LEFT/RIGHT/MIDDLE`.
  - `ts_ns` comes from `steady_clock`.
  - Push to the audio transport. Push non-repeat codes `<256` to the visualizer tap (same filter as
    `src/input_capture.cpp`).
- Clear the held set on `WM_WTSSESSION_CHANGE` lock/unlock, and clear a device's entries on
  `GIDC_REMOVAL`.
- `start()` returns an error if window creation or registration fails. `stop()` posts `WM_QUIT` and
  joins. Nothing logs key codes, scancodes, or device names.

### 7. Control API, CLI, tray, engine entry
- `windows/control_service.{hpp,cpp}`: same `ControlState`/`VisualizerState`/`ControlHandlers`
  types as `src/control_service.hpp`. Server via GIO: `g_bus_own_name(SESSION, "org.takt.Takt",
  DO_NOT_QUEUE)`; object `/org/takt/Takt`; introspection XML copied from
  `tests/fake_takt_service.cpp:20-46`; identical method names/signatures and `StateChanged`.
  `run_ctl(args, bus_name)` is a GIO client copied command-for-command from `src/control_service.cpp`
  (exit codes 0/1/2/64, `volume +N` read-then-set).
- GLib session-bus smoke first: with `gdbus.exe` from `/ucrt64/bin`, run `gdbus call --session
  --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method
  org.freedesktop.DBus.GetId`. If GLib autolaunch fails, add `mingw-w64-ucrt-x86_64-dbus`, ship
  `dbus-daemon.exe` + its `share/dbus-1`, and have `takt.exe` spawn `dbus-daemon --session` when
  `g_bus_get_sync(SESSION)` fails, then retry once. Record which path was used in docs/025.
- `windows/engine_controller.{hpp,cpp}`: a copy of `src/engine_controller.*` that includes the
  Windows adapter headers; `start()` takes no device path; there is no pointer-motion wiring.
- `windows/tray_win.cpp`: `Shell_NotifyIconW` on a hidden top-level window, on its own thread with
  its own message loop.
  - `NIM_ADD` + `NIM_SETVERSION(4)`; re-add on `TaskbarCreated`; tooltip "TAKT — On/Off".
  - Menu: `TrayMenuState`/`build_tray_menu`/`dispatch_tray_menu_click` + a minimal `MenuItem`,
    copied from `src/tray_service.cpp` and `src/dbus_menu.hpp`, translated to an `HMENU` via
    `TrackPopupMenuEx`.
  - Clicks: `NIN_SELECT` → toggle; `WM_CONTEXTMENU` → menu.
  - The menu's "Settings" item `ShellExecuteW`s `takt-settings.exe`. "Quit" calls
    `g_main_context_invoke` to quit the main loop.
  - State changes call `on_change`, which marshals `StateChanged` + settings-dirty onto the GLib
    thread via `g_main_context_invoke`.
- `windows/main_engine.cpp` → `takt.exe`. Copy the flow from `src/main.cpp`: load settings, build the
  bank/profile, `EngineController::start`, control service, tray, settings debounce timer
  (`g_timeout_add`), save on quit, `g_main_loop_run`. Call `setup_windows_env(true)` first.
  - If the name is already owned, `ShellExecuteW` `takt-settings.exe` and exit 3.
  - `SIGINT`/console handling is not needed.
- `windows/main_cli.cpp` → `takt.com`: `setup_windows_env(false)`.
  - `ctl ...` → `run_ctl`.
  - `--list-profiles` / `--check-profiles`: copy from `src/main.cpp:44-79`.
  - No args → `ShellExecuteW` the sibling `takt.exe` and exit 0.
- `windows/visualizer_service.{hpp,cpp}` (API as `src/visualizer_service.hpp:64-94`, minus
  `motion_transport`/`child_alive`): atomics for enabled/position/dismiss/follow-speed (follow speed
  is stored but ignored) + `transport()`. `set_enabled(true)` starts the overlay thread from step 9;
  `set_enabled(false)` stops and joins it.

### 8. Settings window on Windows
- Build `takt-settings` from `src/ui/{takt_settings_main,app,tabs,visualizer_tab,sound_controls,
  kbus_client}.cpp` unchanged, plus `windows/ui/autostart_win.cpp`. That file implements
  `src/ui/systemctl.hpp` as follows:
  - `systemctl_user_is_enabled(...)` returns whether HKCU `Software\Microsoft\Windows\CurrentVersion\
    Run` value `TAKT` exists.
  - `systemctl_user_async({"enable", ...})` writes `"<exe dir>\takt.exe"` (quoted, absolute).
  - `systemctl_user_async({"disable", ...})` deletes the value.
  - Other verbs are ignored.
- The one Linux-file edit, in `src/ui/visualizer_tab.cpp`: in the visibility update at lines 221-223,
  under `#ifdef _WIN32`, always `gtk_widget_set_visible(ctx.viz_follow_speed_row, FALSE)`; the
  `#else` branch keeps the existing line verbatim.

### 9. Overlay (`windows/overlay_win.cpp`)
- Copy from `src/visualizer/viz_app.cpp` the constants (`:65-75`), drawing (`set_rgb_hex`,
  `highlight_factor`, `fade_factor`, `appear_scale`, `rounded_rect`, `draw_glyph`, `box_blur_shadow`,
  `draw_cb` body `:332-396` incl. the shear tilt) and the `tick_cb` animation logic. Reuse unchanged:
  `viz_layout.hpp`, `viz_ripple.hpp`, `viz_spring.hpp`, `viz_dismiss.hpp`, `viz_position.hpp`.
  Drop everything Wayland/probe/`cursor_estimator`.
- Window: `WS_POPUP` with `WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|
  WS_EX_TOPMOST`, sized to the panel + shadow/tilt margin. Draw into a 32-bpp premultiplied DIB via
  `cairo_image_surface_create_for_data`, then `UpdateLayeredWindow(ULW_ALPHA)`. Show with
  `SW_SHOWNOACTIVATE`. Hide after the fade, and stop the 16 ms `SetTimer` while idle.
- Placement:
  - Follow-cursor: `GetCursorPos` each tick. If it fails, hide until a valid sample arrives.
  - Fixed positions: anchor in `rcWork` of `MonitorFromPoint(cursor)`.
  - Scale all geometry by `GetDpiForWindow/96`.
- Font: `"Inter"` if `EnumFontFamiliesExW` finds it, else `"Segoe UI"`.

### 10. Installer (`windows/packaging/`)
- `collect.sh` (run in UCRT64): stage into `build/win-stage/`:
  - `bin/` = the three exes + `gdbus.exe` + the DLL closure from `ntldd -R` filtered to
    `/ucrt64/bin`.
  - `share/glib-2.0/schemas/gschemas.compiled` and `share/icons/{hicolor,Adwaita}`.
  - `lib/gdk-pixbuf-2.0/` loaders + cache.
  - `share/takt/assets/` from `assets/*.wav`.
  - `share/takt/packs/` from `build/win-packs/`. The user copies their CachyOS
    `~/.local/share/takt/packs/*` there once; `build/` is already gitignored.
- `takt.iss` (Inno Setup 6):
  - `PrivilegesRequired=lowest`, `DefaultDirName={localappdata}\Programs\TAKT`, `AppVersion=0.1.0`
    (= PKGBUILD `pkgver`), output `takt-0.1.0-windows-setup.exe`.
  - Files from `build/win-stage/` (packs with `skipifsourcedoesntexist`).
  - Start Menu entries "TAKT" (`bin\takt.exe`) and "TAKT Settings" (`bin\takt-settings.exe`).
  - Append `{app}\bin` to HKCU `Environment\Path`; remove it on uninstall.
  - Finish page: "Launch TAKT", checked.
  - `PrepareToInstall` + `InitializeUninstall`: run `bin\takt.com ctl quit`, then wait ≤3 s.
  - Uninstall always deletes HKCU Run `TAKT`.
  - `InitializeUninstall`: `MsgBox` "Also delete your TAKT settings and sound packs
    (%LOCALAPPDATA%\takt)?" with `MB_YESNO | MB_DEFBUTTON2`. Yes → `DelTree` that folder after the
    uninstall finishes.
- Build: `bash windows/packaging/collect.sh && "$LOCALAPPDATA/Programs/Inno Setup 6/ISCC.exe"
  windows/packaging/takt.iss`. ISCC is installed per-user at
  `C:\Users\Bennett\AppData\Local\Programs\Inno Setup 6\ISCC.exe` (verified).

### 11. Docs/rules touched by the cutover
- `AGENTS.md` §1 repo map: add `windows/`.
- `AGENTS.md` §3: allow GLib/GIO + Cairo in the Windows engine (GTK4 still never in any engine).
  The privacy rule's Windows equivalent: only `windows/input_capture.cpp` registers Raw Input.
- `README.md`: replace "no Windows support" with a Windows section.
- `HANDOFF.md` and the new `docs/025-windows-edition.md` record results using the AGENTS §4 step
  format.
- Execution: see **Execution roster & waves** below.

## Execution roster & waves
The **supervisor** is the OMP session executing this plan. It never writes product code. Its jobs:
prepare prompt files, start the OMP executors, tell the user when to start the CommandCode/OpenCode
executors, merge patches, rebuild, and run checks (AGENTS §4).

| Executor (harness) | Slices | Wave |
|---|---|---|
| DeepSeek V4.1 Flash max (CommandCode, user-launched) | `WinCore` (steps 3+4); `WinInputUi` (steps 6+8) | 1; 2 |
| Gemini 3.8 Flash high (OMP CLI instance #2, user-launched) | `WinDocs` (step 1); `WinPackaging` (step 10); `WinFinalDocs` (step 11) | 1; 2; 4 |
| Luna max (OMP CLI instance #1, user-launched) | `WinAudio` (step 5); `WinEngine` (step 7) | 2; 3 |
| Muse Spark 1.3 xhigh (OpenCode, user-launched) | `WinOverlay` (step 9 + `VisualizerService`) | 2 |

Model strengths drove the split:
- Luna (strongest reasoning) gets the real-time/COM audio driver and the cross-component engine
  integration.
- Muse gets the self-contained graphics port.
- DeepSeek gets precise, table- and copy-driven C++ work.
- Gemini gets docs and installer scripts.

### Supervisor procedure
0. **First action after approval, before anything else:**
   - Create the folder `docs/exec-plans/` (verified absent) and write
     `docs/exec-plans/001-windows-edition.md`, a verbatim copy of this plan.
   - It is the authoritative plan file every executor reads, because CommandCode/OpenCode can't
     read `local://`. Each worker's rsync copy includes `docs/`, so it is visible inside
     `build/wt/<NAME>/`.
   - No slice owns it, so no executor edits it.
   - Done when the file exists and is byte-identical to this plan. Report its path to the user.
1. **Wave 0**
   - Hand the user the step 2 commands and wait for their output.
   - Write `build/prompts/<Slice>.md` for each slice: the **Common worker preamble** with `<NAME>`
     replaced by the slice name, followed by that slice's prompt block, both verbatim.
   - Tell the user the exact file to paste into each external harness, e.g. "CommandCode,
     DeepSeek V4.1 Flash max: paste `build/prompts/WinCore.md`".
   - Every executor runs in a user-launched CLI (two separate OMP instances: #1 Luna max, #2
     Gemini 3.8 Flash high). Each new slice starts a fresh session in its CLI. The user pastes
     the whole `build/prompts/<Slice>.md`, or tells it to read that file and follow it exactly.
2. **Merge, after each slice reports.**
   - Read `build/wt/<NAME>.report.md`.
   - Back up: `tar czf build/backups/pre-<NAME>.tgz --exclude=./build .`
   - `git apply --check build/wt/<NAME>.patch`, then `git apply build/wt/<NAME>.patch`.
   - Run `cmake -S windows -B build/win-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build
     build/win-rel && ctest --test-dir build/win-rel --output-on-failure` (UCRT64 shell).
   - If the check or build fails, restore the backup and send the failure output, verbatim, back to
     the same executor as a follow-up. Never fix it yourself.
3. **Gates**
   - Wave 1 = `WinCore` ∥ `WinDocs`.
   - Wave 2 starts only after `WinCore` is merged and green: `WinAudio` ∥ `WinInputUi` ∥
     `WinOverlay` ∥ `WinPackaging`.
   - Wave 3 = `WinEngine`, after `WinAudio`, `WinInputUi` and `WinOverlay` are merged.
   - Then the supervisor runs `bash windows/packaging/collect.sh` and ISCC (step 10 commands).
     Packaging failures go back to Gemini `WinPackaging`.
   - Live verification (user, Verification section).
   - Wave 4 = `WinFinalDocs`, with the live results pasted into its prompt.
4. After `WinInputUi` merges, hand the user the Linux regression commands (Verification) for
   CachyOS.

## Executor prompts

### Common worker preamble (prepend to every slice prompt; replace `<NAME>`)
```text
ROLE: You are a senior C++/Windows engineer implementing ONE slice of the TAKT Windows edition.
Repository root: C:\Users\Bennett\orca\takt. Slice name: <NAME>.

READ FIRST, fully, before any action: AGENTS.md, then docs/exec-plans/001-windows-edition.md
(the authoritative plan). Section numbers below ("step N") refer to that plan; its details are
binding. If this prompt and the plan disagree, this prompt wins for scope, the plan wins for
technical detail.

YOUR ROLE UNDER AGENTS.md §4: you ARE the worker in its orchestrator/worker pattern. The
orchestrator/supervisor is a different, separate session that merges and verifies your patch.
AGENTS.md §4's "the top-level agent delegates edits to worker subagents" applies to that
supervisor, not to you. Write all code yourself, directly, inside build/wt/<NAME>/. Do not
spawn subagents, do not delegate, and do not stop or wait for a worker to be enabled.
This prompt IS the approved design and scope. Do not stop to ask for design/scope approval,
and do not run brainstorming-style approval gates; start implementing immediately and only
stop for a genuine blocker you record under "Blocked/needs".

HARD RULES (violating any one = slice rejected):
1. Work only inside your isolated copy build/wt/<NAME>/. Outside it, write only
   build/wt/<NAME>.patch and build/wt/<NAME>.report.md.
2. Create/modify ONLY the files listed under FILES YOU OWN. If you need any other file
   changed, do not change it: describe the need under "Blocked/needs" in your report.
3. Never git add/commit/push in the real repository. The throwaway repo inside your copy is
   the only git you may commit to.
4. New API errors: std::expected<T, std::string>. No exceptions escaping public functions,
   no bool error returns.
5. Comments only for a non-obvious "why". No TODO, stub, placeholder, mock, dead or
   #if 0 code. Every function you declare is fully implemented.
6. Never log, print, store, or send key codes, scancodes, device names or device handles.
   Counts only. This includes smoke programs.
7. No dependency beyond: libsndfile, libsamplerate, nlohmann-json, GLib/GIO, Cairo, GTK4
   (takt-settings only), and Win32 system libraries. No Qt. Never link GTK4 into takt/takt_cli.
8. Shell: every command runs in MSYS2 UCRT64 (installed and verified: GCC 16.2.0, CMake 4.4.4,
   gtk4/gio/cairo/sndfile/samplerate pkg-config modules present). If your tool shell is not
   already MSYS2 UCRT64, wrap each command exactly like this (the cwd is preserved):
     C:/msys64/usr/bin/env MSYSTEM=UCRT64 CHERE_INVOKING=1 /usr/bin/bash -lc '<command>'
   ISCC (Inno Setup 6) is at "$LOCALAPPDATA/Programs/Inno Setup 6/ISCC.exe".
9. Never kill processes you did not start. Never run an installer. Registry writes only
   where your slice prompt allows them, and you must undo them before finishing.
10. Throwaway smoke programs live in build/wt/<NAME>/build/smoke/ (gitignored). They never
    appear in the patch.
11. No PASS without observed output. Anything needing human ears or eyes is marked
    USER-PENDING with the exact steps for the user.

SETUP (from the repository root):
  rsync -a --delete --exclude /build/ --exclude /.git/ ./ build/wt/<NAME>/
  cd build/wt/<NAME>
  git init -q && git add -A && git -c user.name=worker -c user.email=worker@local commit -qm base

BUILD/TEST inside your copy:
  cmake -S windows -B build/win-rel -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build/win-rel && ctest --test-dir build/win-rel --output-on-failure

DELIVER (inside build/wt/<NAME>):
  git add -A && git diff --cached --binary HEAD > ../<NAME>.patch
  Write ../<NAME>.report.md with these sections:
  (a) files created/modified;
  (b) every command run, with the last 20 lines of its output;
  (c) the ACCEPTANCE checklist below, each item PASS/FAIL/USER-PENDING with evidence;
  (d) Blocked/needs;
  (e) deviations from the plan, each with its reason.
Stop after delivering. Do not start other slices.
```

### WinCore — DeepSeek V4.1 Flash max (CommandCode), wave 1
```text
SCOPE: plan steps 3 and 4 exactly. Build skeleton, key-code shim, manifests/icon, reused
core library, reused tests, Windows env helper, Windows settings persistence.

FILES YOU OWN (create): windows/CMakeLists.txt; windows/compat/linux/input-event-codes.h;
windows/res/takt_engine.manifest; windows/res/takt_app.manifest; windows/res/takt_engine.rc;
windows/res/takt_app.rc; windows/res/takt.ico; windows/win_env.hpp; windows/win_env.cpp;
windows/settings_win.cpp; windows/tests/settings_win_test.cpp.

REQUIREMENTS:
- input-event-codes.h: download verbatim from
  https://raw.githubusercontent.com/torvalds/linux/master/include/uapi/linux/input-event-codes.h
  (curl -fsSLo). Do not edit it.
- windows/CMakeLists.txt must match plan step 3 exactly, including:
  target takt_win_core; include order compat (BEFORE), windows/, ../src;
  TAKT_WIN_ENGINE_RC / TAKT_WIN_APP_RC cache variables; function takt_win_test(name ...);
  and the final foreach including cmake/{audio,input,overlay,settings_ui,engine}.cmake OPTIONAL.
  Register these reused tests from ../tests unchanged: event_transport_test, key_event_test,
  visualizer_test, sample_mixer_test, sound_pack_test, native_catalog_audio_policy_test,
  settings_logic_test, pointer_input_test. Mirror the root CMakeLists.txt per-test
  properties. If one of them fails to compile solely because of a POSIX API, remove it from
  the list and report the name and the exact compiler error. Never edit tests/.
- win_env.hpp/.cpp: exact declarations from plan step 4 (namespace takt::win: exe_dir,
  local_app_data_dir, setup_windows_env) and the exact env/CWD/log behavior listed there.
  The log is opened with _wfreopen(..., L"w", stderr).
- settings_win.cpp: implements the UNCHANGED src/settings.hpp. Copy the parser/serializer
  from src/settings.cpp verbatim; replace only default_settings_path and save_settings as
  specified in plan step 4 (CREATE_NEW temp, full WriteFile loop, FlushFileBuffers,
  MoveFileExW REPLACE_EXISTING|WRITE_THROUGH, temp deleted on any failure).
- settings_win_test.cpp via takt_win_test: (1) missing file -> defaults; (2) save then load
  round-trips every Settings field; (3) a second save with different values replaces the
  first; (4) a directory named "tä st" under a fresh temp dir round-trips; (5) save to an
  empty path returns an error. Use a unique directory under std::filesystem::temp_directory_path()
  and remove it at the end.
- takt.ico: rsvg-convert -w 16/32/48/256 assets/icons/takt.svg into PNGs in build/smoke, then
  magick them into windows/res/takt.ico.

ACCEPTANCE:
[ ] Configure + build + ctest all pass. List every test name with its result.
[ ] A throwaway build/smoke/env_smoke.cpp, linked to takt_win_core, calls
    setup_windows_env(false) and prints TAKT_ASSET_DIR, XDG_DATA_HOME, XDG_DATA_DIRS and the
    CWD. Output matches plan step 4.
[ ] grep shows no edit outside FILES YOU OWN: run git status --short and paste it.
```

### WinDocs — Gemini 3.8 Flash high (OMP), wave 1
```text
SCOPE: plan step 1 exactly. Documentation only. No code.

FILES YOU OWN: GLOSSARY.md (create); docs/adr/0001-windows-edition-separate-folder.md …
docs/adr/0007-per-user-inno-installer-personal-packs.md (create, the seven names in plan
step 1); docs/023-cross-platform-architecture-plan.md and
docs/024-native-orchestration-prerequisites.md (insert ONE status line directly under the
H1 of each, exact text from plan step 1; change nothing else).

REQUIREMENTS:
- Read skill://domain-modeling, skill://domain-modeling/GLOSSARY-FORMAT.md and
  skill://domain-modeling/ADR-FORMAT.md, and follow those formats.
- Audience: a sophomore software-engineering student. Plain sentences; define jargon in
  one clause the first time it appears (e.g. "IPC (how two programs talk)").
- GLOSSARY.md: exactly the terms listed in plan step 1, plus an "Avoid" note: "version" never
  means edition. No implementation details (no API names, file paths, or libraries).
- Each ADR: Status "Accepted — 2026-10-06", Context, Decision, Consequences (good and bad),
  Rejected alternatives with one reason each. Take the content from plan step 1 and the "User
  decisions" section only. Invent no new decisions.
  ADR 0003 must state: localhost-only bus; carries settings, never keystrokes; acceptable
  for a single-user PC.
  ADR 0004 must state: typing in admin windows may be silent; TAKT never asks for admin.
  ADR 0007 must state: redistribution is blocked by packaging/arch/LICENSE-NOTICE and unclear
  pack licenses.

ACCEPTANCE:
[ ] 1 + 7 new files exist; docs/023 and docs/024 diffs are exactly one added line each
    (paste git diff --stat).
[ ] No line has trailing whitespace: grep -nP '[ \t]+$' over your files returns nothing.
```

### WinAudio — Luna max (OMP), wave 2
```text
SCOPE: plan step 5 exactly. WASAPI audio boundary for the Windows engine.

FILES YOU OWN (create): windows/audio_boundary.hpp; windows/audio_boundary.cpp;
windows/cmake/audio.cmake.

PUBLIC CONTRACT (binding; WinEngine compiles against it). windows/audio_boundary.hpp,
namespace takt, includes event_transport.hpp, key_event.hpp, sample_mixer.hpp:
  struct AudioBoundaryCounters { std::atomic<uint64_t> voices_started, voices_dropped,
    presses, releases, repeats, consumed_total, budget_exhausted; }  // NO last_code
  inline constexpr std::size_t kMaxEventsPerCallback = 32;
  class AudioBoundary {
   public:
    explicit AudioBoundary(SoundBank samples = {}, MixerVariation variation = {});
    ~AudioBoundary();  non-copyable;
    std::expected<void, std::string> start(KeyEventTransport& transport);
    void stop();
    const AudioBoundaryCounters& counters() const;
    set_enabled/enabled/set_master_gain/master_gain/set_stereo_width/stereo_width/
      set_tone/tone  -- identical signatures and forwarding to src/audio_boundary.hpp:82-92;
    void swap_bank(std::unique_ptr<const SoundBank> bank);
    std::size_t retired_bank_count() const noexcept;
  };

REQUIREMENTS:
- Copy swap_bank/retired_ lifetime logic and the process() drain+mix body from
  src/audio_boundary.cpp, removing every last_code use. Keep the 32-event budget once per
  wake and the <=4096-frame chunking.
- WASAPI exactly per plan step 5: one owner thread, COM MTA, default eRender/eConsole,
  shared + EVENTCALLBACK|AUTOCONVERTPCM|SRC_DEFAULT_QUALITY, 48 kHz stereo float32,
  prefill silence, MMCSS "Audio", WaitForMultipleObjects{stop, device_changed, audio}.
  Default-device follow via IMMNotificationClient that ONLY calls SetEvent. Reinit on that
  event or on AUDCLNT_E_DEVICE_INVALIDATED; with no device, retry every 1000 ms waiting on
  stop.
- start() returns only after the first successful stream start, or returns the error. stop()
  is idempotent and joins the thread; the destructor calls stop().
- Between GetBuffer and ReleaseBuffer: no allocation, locks, logging or exceptions.
- audio.cmake: target_sources(takt_win_core PRIVATE audio_boundary.cpp);
  target_link_libraries(takt_win_core PUBLIC ole32 avrt uuid).
- Include the ponytail comment from plan step 5 verbatim.

ACCEPTANCE:
[ ] Build + ctest green.
[ ] Throwaway build/smoke/audio_smoke.cpp builds the default bank the same way src/main.cpp
    does (asset dir via TAKT_ASSET_DIR=<copy>/assets), starts AudioBoundary, and pushes
    KEY_A Down/Up every 500 ms for 5 s. It prints presses and voices_started (both >= 10) and
    exits 0.
[ ] RT review: in the report, list every statement between GetBuffer and ReleaseBuffer and
    confirm each is allocation-, lock- and exception-free.
[ ] USER-PENDING: user runs audio_smoke and hears 10 clicks; reruns it with a 20 s variant,
    switches the default output device mid-run, and hears clicks move. Give the exact commands.
```

### WinInputUi — DeepSeek V4.1 Flash max (CommandCode), wave 2
```text
SCOPE: plan steps 6 and 8 exactly. Raw Input capture plus the Windows build of the GTK4
Settings window.

FILES YOU OWN: windows/scancode_map.hpp; windows/input_capture.hpp; windows/input_capture.cpp;
windows/tests/scancode_map_test.cpp; windows/cmake/input.cmake; windows/ui/autostart_win.cpp;
windows/cmake/settings_ui.cmake; src/ui/visualizer_tab.cpp (ONLY the follow-speed visibility
statement at lines ~221-223, wrapped exactly as plan step 8 says; byte-identical elsewhere).

PUBLIC CONTRACT (binding). windows/input_capture.hpp, namespace takt:
  class InputCapture {
   public:
    InputCapture() = default; ~InputCapture(); non-copyable;
    std::expected<void, std::string> start(KeyEventTransport& transport);
    void stop();
    bool connected() const noexcept;   // true while registered and the thread is running
    void set_visualizer_transport(KeyEventTransport* transport) noexcept;
  };
windows/scancode_map.hpp:
  constexpr std::optional<uint16_t> to_input_code(uint16_t make, bool e0) noexcept;

REQUIREMENTS:
- Mapping table, Pause via VKey == VK_PAUSE, E1 skip, fake-shift ignore: exactly plan step 6.
- Capture thread exactly per plan step 6: HWND_MESSAGE window; keyboard (1/6) + mouse (1/2)
  with RIDEV_INPUTSINK|RIDEV_DEVNOTIFY; WTSRegisterSessionNotification; held set keyed by
  (hDevice, code); Down/Repeat/Up rules; mouse L/R/M buttons -> BTN_LEFT/RIGHT/MIDDLE;
  steady_clock ts_ns; visualizer tap gets non-repeat codes < 256 (same filter as
  src/input_capture.cpp); clear held set on lock/unlock and per-device on GIDC_REMOVAL.
  start() is synchronous: it returns an error if window creation/registration fails.
  stop() posts WM_QUIT and joins; it is idempotent.
- input.cmake: add input_capture.cpp to takt_win_core; link user32 wtsapi32;
  takt_win_test(scancode_map_test tests/scancode_map_test.cpp).
- scancode_map_test cases: A, Esc, F12, Enter vs keypad Enter, left vs right Ctrl and Alt,
  arrows vs keypad 8/4/6/2, E0 2A ignored, an unmapped code -> nullopt.
- autostart_win.cpp implements the UNCHANGED src/ui/systemctl.hpp per plan step 8.
  HKCU\Software\Microsoft\Windows\CurrentVersion\Run, value name TAKT, data
  "\"<exe dir>\\takt.exe\"" (exe dir from GetModuleFileNameW). Unknown verbs do nothing.
- settings_ui.cmake: add_executable(takt-settings WIN32 ...) from the same src/ui sources the
  root CMakeLists.txt uses for takt-settings, except src/ui/systemctl.cpp, which is replaced
  by windows/ui/autostart_win.cpp, plus ${TAKT_WIN_APP_RC}. Link PkgConfig::GTK4. Also
  add_executable(fake_takt_service ../tests/fake_takt_service.cpp) linking PkgConfig::GIO
  (smoke helper only, no add_test).

ACCEPTANCE:
[ ] Build + ctest green, including scancode_map_test.
[ ] Throwaway build/smoke/input_smoke.cpp starts InputCapture, then uses SendInput to inject
    Left Shift (scancode 0x2A, KEYEVENTF_SCANCODE) press/release 5 times — Shift only, never a
    character key. It prints only the counts: Down=5 Up=5, and exits 0.
[ ] Throwaway autostart smoke: enable -> `reg query HKCU\Software\Microsoft\Windows\CurrentVersion\Run
    /v TAKT` shows the quoted path; disable -> value absent. Paste both outputs. Leave it
    disabled.
[ ] gdbus session smoke from plan step 7 output pasted. Then: start fake_takt_service per its
    usage (read tests/fake_takt_service.cpp), start takt-settings with TAKT_BUS_NAME set to the
    same name, confirm it is still running after 5 s, then close both.
    USER-PENDING: user eyeballs the window (tabs, volume pill, tone pad; follow-speed row
    hidden when "Follow cursor" is selected).
[ ] git diff of src/ui/visualizer_tab.cpp touches only the #ifdef block (paste it).
```

### WinOverlay — Muse Spark 1.3 xhigh (OpenCode), wave 2
```text
SCOPE: plan step 9 plus the Windows VisualizerService from plan step 7 (last bullet).
In-process pop-up keyboard overlay.

FILES YOU OWN (create): windows/visualizer_service.hpp; windows/visualizer_service.cpp;
windows/overlay_win.hpp; windows/overlay_win.cpp; windows/cmake/overlay.cmake.

PUBLIC CONTRACT (binding). windows/visualizer_service.hpp, namespace takt, includes
event_transport.hpp, key_event.hpp, visualizer_wire.hpp:
  class VisualizerService {
   public:
    VisualizerService(); ~VisualizerService(); non-copyable;
    void set_enabled(bool enabled);            // true starts the overlay thread, false stops+joins
    bool enabled() const noexcept;
    void set_position(viz::Position position);
    viz::Position position() const noexcept;
    void set_dismiss_ms(uint32_t ms);          // clamps [250, 5000]
    uint16_t dismiss_ms() const noexcept;
    void set_follow_speed(double multiplier);  // stored via viz::follow_speed_to_step; not used
    double follow_speed() const noexcept;      // viz::follow_speed_from_step
    KeyEventTransport& transport() noexcept;   // sole consumer: the overlay thread
  };
  Settings are read by the overlay thread each tick through atomics; no mutex on the tick path.

REQUIREMENTS:
- Copy constants, drawing and animation from src/visualizer/viz_app.cpp exactly as plan step 9
  lists (lines ~65-75, 150-255, 332-470), including the shear tilt. Reuse UNCHANGED:
  viz_layout.hpp, viz_ripple.hpp, viz_spring.hpp, viz_dismiss.hpp, viz_position.hpp. Drop all
  Wayland, probe and cursor_estimator code.
- Window, styles, DIB + cairo_image_surface_create_for_data + UpdateLayeredWindow(ULW_ALPHA),
  SW_SHOWNOACTIVATE, 16 ms SetTimer only while active, hide after fade: exactly plan step 9.
  Window class name: "TaktOverlay".
- Placement: follow-cursor uses GetCursorPos each tick (on failure, hide until valid). Fixed
  positions anchor in rcWork of MonitorFromPoint(cursor). Scale by GetDpiForWindow/96.
  Font "Inter" if EnumFontFamiliesExW finds it, else "Segoe UI".
- The overlay never activates, never takes focus, and passes every click through.
- overlay.cmake: add both .cpp files to takt_win_core; link PkgConfig::CAIRO user32 gdi32.

ACCEPTANCE:
[ ] Build + ctest green.
[ ] Throwaway build/smoke/overlay_smoke.cpp, linked with ${TAKT_WIN_ENGINE_RC}:
    1. Enable, position bottom-center, push Down/Up for KEY_A..KEY_F over 2 s. Assert
       FindWindowW(L"TaktOverlay") is visible during activity and hidden 1 s after
       dismiss_ms elapses.
    2. Repeat with follow-cursor.
    3. set_enabled(false) joins cleanly.
    Print PASS/FAIL per assertion, exit 0 only if all pass.
[ ] USER-PENDING: user runs overlay_smoke and confirms the look matches Linux (panel, tilt,
    ripple, fade). Clicks pass through and focus stays on their window. Screenshots must be
    cropped to the overlay only (never full screen).
```

### WinPackaging — Gemini 3.8 Flash high (OMP), wave 2
```text
SCOPE: plan step 10 exactly. Staging script + Inno Setup script. Never run the produced
installer.

FILES YOU OWN (create): windows/packaging/collect.sh; windows/packaging/takt.iss.

REQUIREMENTS:
- collect.sh (bash, set -euo pipefail, run from repo root in UCRT64). Input:
  build/win-rel/{takt.exe,takt.com,takt-settings.exe}. Output: build/win-stage/ with layout
  bin/, share/glib-2.0/schemas/gschemas.compiled, share/icons/{hicolor,Adwaita},
  lib/gdk-pixbuf-2.0/ (+ loaders.cache), share/takt/assets/ (assets/*.wav),
  share/takt/packs/ (copied from build/win-packs/ if it exists, otherwise an empty dir).
  - Collect the DLL closure with `ntldd -R` on all three exes + gdbus.exe, keeping only paths
    under /ucrt64/bin.
  - Copy /ucrt64/bin/gdbus.exe into bin/.
  - Start with rm -rf build/win-stage. Missing input exes -> exit 1 with a clear message.
- takt.iss: every item of plan step 10 — PrivilegesRequired=lowest;
  DefaultDirName={localappdata}\Programs\TAKT; AppVersion=0.1.0;
  OutputBaseFilename=takt-0.1.0-windows-setup; OutputDir=build/win-installer; SetupIconFile
  windows/res/takt.ico; packs with skipifsourcedoesntexist; Start Menu "TAKT" and
  "TAKT Settings"; user PATH add/remove of {app}\bin (HKCU Environment, no duplicates,
  ChangesEnvironment=yes); Finish "Launch TAKT" checked; `{app}\bin\takt.com ctl quit` in
  PrepareToInstall and InitializeUninstall, then wait up to 3 s; always delete HKCU Run value
  TAKT on uninstall; MsgBox "Also delete your TAKT settings and sound packs
  (%LOCALAPPDATA%\takt)?" MB_YESNO|MB_DEFBUTTON2, Yes -> DelTree after uninstall.

ACCEPTANCE:
[ ] bash -n windows/packaging/collect.sh passes.
[ ] Fake stage test: create build/smoke/fakestage with placeholder files in the step 10
    layout, compile takt.iss against it (pass the stage dir via /D define that takt.iss uses,
    default build/win-stage), and confirm ISCC exits 0 and produces the setup exe. Do NOT
    run the setup exe.
[ ] Report lists every [Code] function with a one-line description.
```

### WinEngine — Luna max (OMP), wave 3
```text
SCOPE: plan step 7 exactly (except the VisualizerService bullet, already delivered).
Engine integration: controller, Control1 over GIO, CLI, tray, entry points.

FILES YOU OWN (create): windows/engine_controller.hpp; windows/engine_controller.cpp;
windows/control_service.hpp; windows/control_service.cpp; windows/tray_win.hpp;
windows/tray_win.cpp; windows/main_engine.cpp; windows/main_cli.cpp; windows/cmake/engine.cmake.

INPUTS ALREADY MERGED (read, do not modify): windows/audio_boundary.hpp,
windows/input_capture.hpp, windows/visualizer_service.hpp, windows/win_env.hpp, src/settings.hpp.

REQUIREMENTS:
- First run the gdbus session-bus smoke from plan step 7. If it fails, apply the dbus-daemon
  fallback in main_engine.cpp and record under Blocked/needs that collect.sh must ship
  dbus-daemon.exe + share/dbus-1 (you do not own collect.sh).
- engine_controller: copy src/engine_controller.{hpp,cpp}. Include the Windows adapter
  headers. start() takes no device path. Remove pointer-motion wiring and
  update_pointer_motion_tap.
- control_service: same ControlState/VisualizerState/ControlHandlers as
  src/control_service.hpp. Object /org/takt/Takt, interface org.takt.Control1, introspection
  XML copied from tests/fake_takt_service.cpp:20-46. Name org.takt.Takt (honor TAKT_BUS_NAME
  exactly as src does). `int run_ctl(const std::vector<std::string>& args, const std::string& bus_name)`
  copies every command, output string and exit code (0/1/2/64) from src/control_service.cpp.
- tray_win: exactly plan step 7 tray bullet. Copy TrayMenuState/build_tray_menu/
  dispatch_tray_menu_click from src/tray_service.cpp, and a minimal MenuItem from
  src/dbus_menu.hpp. Left click (NIN_SELECT) toggles; WM_CONTEXTMENU shows the menu; no
  middle-click; TaskbarCreated re-adds. Icon from resource 1. The Settings item launches
  takt-settings.exe next to the exe. Quit and state changes are marshalled with
  g_main_context_invoke.
- main_engine.cpp (takt.exe) and main_cli.cpp (takt.com): exactly plan step 7. Single
  instance: name already owned -> ShellExecuteW takt-settings.exe, exit 3. takt.com with no
  args -> ShellExecuteW sibling takt.exe, exit 0.
- engine.cmake: add_executable(takt WIN32 main_engine.cpp ${TAKT_WIN_ENGINE_RC}) and
  add_executable(takt_cli main_cli.cpp ${TAKT_WIN_APP_RC}) with OUTPUT_NAME takt, SUFFIX .com.
  Add the other new .cpp files to takt_win_core. Link PkgConfig::GIO PkgConfig::GLIB shell32
  user32. Never link GTK4.

ACCEPTANCE (paste outputs). Run from build/win-rel with TAKT_ASSET_DIR=<copy>/assets:
[ ] Build + ctest green.
[ ] ./takt.exe & ; sleep 2 ; ./takt.com ctl status -> state printed, exit 0.
[ ] ./takt.com ctl volume 40 ; ./takt.com ctl status -> shows 40%.
[ ] ./takt.com ctl bogus -> exit 64.
[ ] A second ./takt.exe exits 3 (record that the Settings window opened, then close it).
[ ] ./takt.com ctl quit ; sleep 1 ; ./takt.com ctl status -> exit 2.
[ ] %LOCALAPPDATA%\takt\takt.log exists and contains no key codes. Paste its contents.
[ ] USER-PENDING: tray left-click toggles sound; right-click menu works; profile switch is
    audible.
```

### WinFinalDocs — Gemini 3.8 Flash high (OMP), wave 4
```text
SCOPE: plan step 11 docs, after live verification. The supervisor appends the user's live
results verbatim below this prompt.

FILES YOU OWN: AGENTS.md (§1 repo map line for windows/; §3 rule text from plan step 11
only); README.md (replace the "no Windows/macOS support" sentence with a "Windows edition"
section: install, uninstall, `takt ctl`, known limits — Fn/media keys silent, admin windows
may be silent, exclusive-fullscreen games hide the overlay); HANDOFF.md (new dated
"Current next step" paragraph); docs/025-windows-edition.md (create, AGENTS §4 step-report
format: goal, what was built, what was verified and how, what's still open).

REQUIREMENTS: Record only results present in the slice reports
(build/wt/*.report.md) and the appended live results. Anything unrun is "NOT RUN". Plain
language. No other files.

ACCEPTANCE: [ ] every claim in docs/025 cites a report file or the live-results block;
[ ] no trailing whitespace.
```

## Critical files & anchors
- `src/sound_pack.cpp:605-626`: `list_packs()` env-var contract that `setup_windows_env` exploits.
- `src/audio_boundary.cpp` `process()` + `swap_bank()`: RT body and bank lifetime copied into the
  WASAPI driver.
- `src/visualizer/viz_app.cpp:65-75,150-255,332-470`: drawing/animation copied into the overlay.
- `tests/fake_takt_service.cpp:20-46`: Control1 introspection XML for the GIO server.
- `src/ui/visualizer_tab.cpp:221-223`: the single sanctioned Linux-file edit.

## Verification
- Build + unit tests (UCRT64 shell, repo root): `cmake -S windows -B build/win-rel -G Ninja
  -DCMAKE_BUILD_TYPE=Release && cmake --build build/win-rel && ctest --test-dir build/win-rel
  --output-on-failure`. All tests pass, including `scancode_map_test` and `settings_win_test`.
- Control smoke (agent-run): start `build/win-rel/takt.exe` with `TAKT_ASSET_DIR` pointing at
  `assets`.
  - `takt.com ctl status` prints the state and exits 0.
  - `takt.com ctl volume 40`, then `status`, shows 40%.
  - `takt.com ctl bogus` exits 64.
  - After `takt.com ctl quit`, `takt.com ctl status` exits 2.
  - A second `takt.exe` exits 3 and opens Settings.
  - `takt.log` contains no key codes.
- Live (user-run; hand over exact steps, wait for output). Installed
  `takt-0.1.0-windows-setup.exe` without a UAC prompt, then:
  - Typing in Notepad clicks.
  - Two keyboards both click.
  - A profile switch from the tray changes the sound.
  - Left-click on the tray toggles sound.
  - The Settings volume pill changes loudness.
  - Plugging in headphones moves the clicks there.
  - The overlay appears bottom-center on the monitor holding the mouse. Follow-cursor tracks the
    real pointer. Clicks pass through the overlay. It never steals focus.
  - The follow-speed slider is hidden.
  - Launch-at-login on → `reg query HKCU\Software\Microsoft\Windows\CurrentVersion\Run /v TAKT`
    shows the path, and TAKT starts after sign-out/in. Off → the value is gone.
  - Typing in an elevated PowerShell: record whether it clicks (silence is accepted).
  - Uninstall → the prompt appears; "No" keeps `%LOCALAPPDATA%\takt`.
  - Screenshots are cropped to the window/overlay only.
- Linux regression (user on CachyOS): `cmake --build build/integ-rel && ctest --test-dir
  build/integ-rel --output-on-failure` stays green. In takt-settings → Visualizer → Follow cursor,
  the follow-speed slider is still visible.
- RT path on Windows: ASAN/TSAN aren't used for the MinGW build. Check the render span by reading
  the drain/mix code from `ReleaseBuffer` back to `GetBuffer`: no `new`/`std::vector` growth/mutex/
  logging. Record the result in docs/025.

## Assumptions & contingencies
- "6 Luna high/max" means the model family Luna, run at **max** for both Luna slices. If OMP's
  model selector for Luna/Gemini isn't obvious, the supervisor asks the user for the exact
  selector string once, then uses it for every spawn. Never substitute another model.
- If an external executor (CommandCode/OpenCode) can't finish a slice after two follow-ups with
  failure output, the supervisor asks the user whether to reassign that slice to Luna max.
- A slice report with any FAIL item is never merged. USER-PENDING items are collected and
  handed to the user together during live verification.
- Windows 11 is untested. If the user later needs it, run the same live list there.
- GLib session-bus autolaunch failing → use the bundled `dbus-daemon` fallback from step 7.
- If an MSYS2 package name in step 2 doesn't resolve, search with `pacman -Ss <name>` and use the
  `mingw-w64-ucrt-x86_64-` match. Never switch toolchain.
- Fn (`KEY_FN`) and laptop media keys aren't visible to Windows; they stay silent there (documented
  limit).
- Packs are the user's own and trusted. `sound_pack.cpp`'s POSIX-style containment isn't hardened
  for Windows path forms (documented limit; personal use).
