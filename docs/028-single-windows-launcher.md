# One Windows launcher entry

Date: 2026-10-18.

## Goal

Show one TAKT application in the Windows launcher.

## Root cause and change

The installed Start menu contained `TAKT.lnk` and `TAKT Settings.lnk`.
They targeted `takt.exe` and `takt-settings.exe` in the same installation.
Both came from the `[Icons]` table in `windows/packaging/takt.iss`.

The installer now creates only `TAKT.lnk`.
Its `[InstallDelete]` table removes the exact legacy `TAKT Settings.lnk` path on an upgrade.
Inno Setup processes this table before installation, as documented in its
[InstallDelete reference](https://jrsoftware.org/ishelp/topic_installdeletesection.htm).

The existing TAKT entry still starts the engine and tray.
Settings remains available from the tray and by launching TAKT while its engine is running.
No runtime source changes were needed.

The current machine's legacy shortcut was moved into `build/launcher-fix/removed-shortcut/`.
The retained shortcut matches its backup byte for byte.

## Verification

The native Windows application inventory reproduced the duplicate before the change.
Repeating the same check afterward produced these results:

```text
FAIL: expected one TAKT launcher entry; got 2.
PASS: expected one TAKT launcher entry; got 1.
```

Launching the remaining TAKT entry opened the installed `TAKT Settings` window.
The window was inspected through a bounded native screenshot, then closed.
The original engine remained running with PID 23936 throughout the check.
Evidence is recorded in `build/launcher-fix/verification.json`.

Inno Setup compiled the changed script successfully.
The initial build exposed stale staged engine and CLI files.
The final build used the currently installed application directory as `StageDir`.
This preserves the installed payload in the rebuilt package.
The rebuilt installer is `build/win-installer/takt-0.1.0-windows-setup.exe`.
The previous installer is backed up under `build/launcher-fix/`.

Diff and whitespace checks passed for the changed installer and this report.
The complete installer was not run, so its upgrade cleanup has compile verification only.
Application and Linux sanitizer suites were not run for this packaging-only change.

## Principles used

- Fix Root Causes moved the correction into the installer and included upgrade cleanup.
- Laziness Protocol kept runtime code out of this change.
- Model the Domain kept shortcut creation and cleanup in their existing installer tables.
- Prove It Works required the native application inventory and the installed Settings window check.
