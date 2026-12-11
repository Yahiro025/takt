# Per-User Inno Setup Installer with Personal Sound Packs

**Status:** Accepted — 2026-10-06

## Context

The Windows edition of TAKT requires an installer that allows standard users to install, configure, and uninstall the application cleanly without requiring administrator privileges. The target setup also bundles 44 keyboard sound packs collected by the user for immediate use.

## Decision

Package the Windows edition with Inno Setup using `PrivilegesRequired=lowest` to create a per-user installer that installs into `%LOCALAPPDATA%\Programs\TAKT`. The installer bakes in the user's 44 personal sound packs; redistribution is blocked by packaging/arch/LICENSE-NOTICE and unclear pack licenses.

## Consequences

- Good: Users can install, update, and remove the application without administrative rights or UAC (User Account Control, the Windows administrative permission prompt) elevation prompts.
- Good: Bundling the sound packs provides full parity with the user's existing Linux environment immediately upon installation.
- Bad: Because third-party sound pack license terms are varied and unverified, the generated installer executable cannot be redistributed publicly.

## Rejected alternatives

- System-wide installer requiring administrative rights: Rejected because TAKT is a personal user-space utility that does not need machine-level permissions or system directory changes.
- Windows App SDK / MSIX package: Rejected because Inno Setup is simpler, easier to customize for per-user directories, and avoids complex Windows store packaging requirements.
