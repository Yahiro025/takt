# Step 022 — Rename the project to takt

## Goal

Rename the project `keeby` → `takt` as a clean break, and add a root `README.md`
describing what the project is, what it is for, what inspired it, its
architecture, and its tech stack. Behavior, dependencies, audio processing, and
security boundaries are unchanged.

## What changed

Application identifiers were renamed throughout the tracked source:

| Area | Old | New |
|---|---|---|
| Engine binary / package / project | `keeby` | `takt` |
| Input helper | `keeby-inputd` | `takt-inputd` |
| Settings / overlay | `keeby-settings`, `keeby-visualizer` | `takt-settings`, `takt-visualizer` |
| Pack-fetch command | `keeby-fetch-packs` | `takt-fetch-packs` |
| Core library / C++ namespace | `keeby_core`, `keeby::` | `takt_core`, `takt::` |
| D-Bus client class | `KeebyClient` | `TaktClient` |
| Macros / env vars | `KEEBY_*` | `TAKT_*` |
| D-Bus bus / path / interface | `org.keeby.Keeby`, `/org/keeby/Keeby`, `org.keeby.Control1` | `org.takt.Takt`, `/org/takt/Takt`, `org.takt.Control1` |
| GTK application ID | `org.keeby.Settings` | `org.takt.Settings` |
| Config / packs | `~/.config/keeby`, `~/.local/share/keeby` | `~/.config/takt`, `~/.local/share/takt` |
| Install paths / group | `/usr/share/keeby`, `/usr/lib/keeby`, group `keeby` | `/usr/share/takt`, `/usr/lib/takt`, group `takt` |
| Service / desktop / sysusers | `keeby.service`, `keeby.desktop`, `keeby.conf` | `takt.service`, `takt.desktop`, `takt.conf` |
| CMake options / test macros | `KEEBY_BUILD_*`, `FAKE_KEEBY_*`, `fake_keeby_*` | `TAKT_BUILD_*`, `FAKE_TAKT_*`, `fake_takt_*` |

Renamed files (via `git mv`): `packaging/takt.{service,desktop,conf}`,
`packaging/arch/takt.install`, `scripts/install-takt-inputd.sh`,
`scripts/uninstall-takt-inputd.sh`, `src/ui/takt_settings_main.cpp`,
`tests/fake_takt_service.cpp`, `tests/fake_takt_visualizer.cpp`,
`assets/icons/takt.svg`. `packaging/arch/PKGBUILD` now builds `pkgname=takt`
with `-DTAKT_ASSET_DIR` / `-DTAKT_HELPER_PATH` and `pkgrel=13`.

Current docs refreshed: `AGENTS.md` (title, repo map, commands, rules, doc
index), `HANDOFF.md` (title, rename notice, §1, §3 architecture diagram),
`CONTEXT.md` (title). New files: root `README.md` and this report.

Intentionally preserved (provenance, not branding): `getkeeby.com` URLs,
`keeby-native-*` / `keeby-web-*` pack IDs, `keeby-native-sound-manifest.json`
and the web-board config filename, `KeebyCatalog*` playback-policy names,
comments describing the original product's UI/sound/panel ("Keeby's order",
"Keeby groups", "Keeby's dark panel/grid/switch colors"), the `Keeby 1.10.4`
source version, and all pre-rename history and recorded evidence in `docs/`,
`HANDOFF.md`, `.scratch/`, and `experiments/`. `brag-output/` media was left
untouched. No automatic migration or cleanup of old `keeby` settings, packs,
services, or groups.

## Verification

- Bulk rename ran over `CMakeLists.txt`, `src/`, `tests/`, `tools/`,
  `packaging/`, `assets/icons/takt.svg`, and four scripts (90 files modified),
  with placeholder protection for every exception class above; zero placeholder
  leftovers and zero `takt-native-` / `takt-web-` / `gettakt` accidents.
  Ten files renamed via `git mv`, two files added (`README.md`, this report).
- Residual `keeby` (case-insensitive) audit: every remaining hit in the renamed
  scope is an approved exception (pack IDs, source manifest/config names,
  `KeebyCatalog*`, product-reference comments, source version/URL); `scripts/`
  residuals are confined to the source manifest JSONs and the import script's
  source references. Out-of-scope residuals (`docs/` history, `.scratch/`,
  `experiments/`, `build/` worker copies, `brag-output/`) documented, not
  changed.
- `git diff --check` clean; new files checked for trailing whitespace.

Not run here (Windows checkout): native Linux Release + ASAN/UBSAN + TSAN
suites, `takt --check-profiles`, and `makepkg` `check()`. They must run on the
target machine before the renamed package ships.

## Still open

1. Linux verification of the renamed tree (build all targets, full ctest
   matrix with the four documented TSAN exclusions, profile check, package
   build + `check()`).
2. User-run transition: disable `keeby.service`, remove the `keeby` package,
   install `takt-0.1.0-13`, join the `takt` group, reboot, enable
   `takt.service`. Never run both engines at once.
3. The pre-existing live acceptance items in `HANDOFF.md` §6g (settings-window
   visual check, hardware button/Fn capture, fresh helper-security review,
   controlled listening, cursor-tracking visual check) carry over unchanged.
4. License still unchosen (`custom` placeholder).
