# Step 024 — Native orchestration prerequisites (Phase 0/1/2 scope)
Superseded for the Windows edition by docs/adr/0001–0007 and docs/025-windows-edition.md.

**Status:** Prerequisites and candidate corrections recorded; nothing is integrated, compiled, tested, or accepted by this report. No Phase 0/1/2 implementation is claimed complete. This report covers only Phase 0 privacy removal, Phase 1 key identity, and the conditional Phase 2 portable core/build/settings slice of [report 023](023-cross-platform-architecture-plan.md); later phases remain out of scope.

## Goal

Record the available native-worker, toolchain, and source-preparation evidence while keeping implementation and acceptance gates explicit. Phase 0 must be verified before Phase 1; Phase 2 must not advance before Phase 1 verification.

- **Phase 0 — privacy prerequisite:** remove `last_code` retention/store, the shutdown diagnostic, obsolete lock-free assertion, and its two test assertions while retaining aggregate counters only. Raw keystrokes must not enter diagnostics, logs, or public IPC.
- **Phase 1 — key identity:** introduce the project-owned `takt::input_code::*` domain with unchanged evdev values, migrate the full caller/test inventory, and preserve the 16-byte and 8-byte wire ABIs and behavior.
- **Phase 2 — portable core and path/persistence split:** only after Phase 0 and Phase 1 verification; implement Unicode path handling and decoder work at both `src/sample_mixer.cpp` and `src/sound_pack.cpp`, plus the Windows saver. Phase 6 reuses that saver and extracts actual control/tray models only when they are genuinely extracted; no duplicate saver, stubs, or placeholder target work.

## Evidence and current state

### Native reviews and authorship

- The completed native key and build inventory reviews are retained in `build/wt/NativeKeyInventory-20261006/` and `build/wt/NativeBuildInventory-oclv55/`. Their native evidence records identify CommandCode 1.74.1, the requested DeepSeek V4.1 Flash at max effort, and substantive read-only tool work. These are scoped inventory reviews, not approval of every architecture inventory and not Phase 1 acceptance.
- The corrections carried into report 023 are from the genuine interactive CommandCode session retained in `build/wt/NativePlanCorrection-20261006/interactive-*`. The earlier print-mode permission denial and empty patch in that worktree are history from a different attempt, not evidence that the interactive correction failed.
- The interactive Muse export at `build/wt/NativePrivacyInteractive/native-ui-session-export.json`, session `ses_ef2d9897affeV14aBpc5VlY6Nq`, records `muse-spark-1.3-contributor-free` / `opencode` / `xhigh` and five completed read/tool-call turns. Its final substantive review response was not persisted after a private transport disconnect. Therefore the review outcome is unavailable: launch and reads do not establish completion, approval, failure, or rejection. This remains historical limited evidence; the user now selects Luna High and permits Gemini High, with no browser or desktop automation.
- The independent Gemini 3.8 Flash High static review of the isolated Phase 0 patch found no issues. It is static review only; compilation, runtime, Linux Release, ASAN/UBSAN, and TSAN remain NOT RUN, and the source patch remains isolated and unintegrated.
- The published usage-reset audit parsed the complete own-session JSONL (1,139 records; 5,164,492 bytes). It found no recorded dedicated reset action and could not attribute the user's reported Codex usage-limit reset to an explicit assistant/native action or automatic host/provider event; the account/provider usage-window and reset trace is absent. The reported reset is accepted as the user's ground-truth observation; this does not establish that no reset occurred, prove an automatic reset, or identify a cause. No raw logs or account identifiers are included.
- Earlier headless HTTP 403 attempts are route-specific history only. They do not establish that the requested interactive route failed authentication, provider incompatibility, authorization unreachability, or the cause of a reported usage-limit reset. No substitute model or cause is asserted.
- The installed Ponytail FULL skill was read from the exact installed path and applied to this work. The key/build native runs likewise recorded the explicit skill path and full rules; no separate skill-activation event is claimed.

### Windows and Linux environment boundary

- Provisioning artifacts under `build/architecture/provisioning/` record Microsoft Build Tools 17.14.41 / MSVC 14.44.35207, CMake 3.31.6-msvc6, and Ninja 1.12.1. The corrected throwaway C++23 `std::expected<uint16_t, const char*>` smoke exited 0 and printed `TAKT_MSVC_CXX23_SMOKE_OK`; its C4244 warning came from the throwaway initializer. This is a compiler/library smoke only, not a project/header/build acceptance result.
- WSL 2.7.13 and the Windows Subsystem for Linux and VirtualMachinePlatform features were installed/enabled. The recorded `wsl --install -d archlinux --no-launch` operation reached the reboot boundary; its decoded log says changes are ineffective until reboot. No automatic restart or runnable Arch distro is established. No Linux configure/build, tests, profile checks, parity, sanitizer, or live gates were run in this continuation.
- The exact next Linux prerequisite is the user-controlled Windows restart when ready. After the restart is reported, native-owned WSL/Arch setup resumes. WSL features are installed, but restart remains required; Arch is not runnable or proved. No automatic reboot occurred or is authorized. The user is not asked to install the project manually; do not reboot on the user's behalf.

### Candidate Phase 0 source patch

The separate isolated candidate `build/wt/LunaPrivacyPhaseZero.patch` has SHA-256 `8adad1f9aa142f272d4006980796a46d483c8f3f5ab562d768e63041777f295f` and changes only `src/audio_boundary.hpp`, `src/audio_boundary.cpp`, `src/main.cpp`, and `tests/audio_boundary_test.cpp`. Its diff removes the `last_code` field/store/diagnostic/lock-free assertion and the two direct assertions, retaining the existing aggregate assertions. Gemini 3.8 Flash High independently found no issues in a static review. The patch has not been integrated, compiled, or runtime-tested; Linux Release, ASAN/UBSAN, and TSAN are NOT RUN. Phase 0 remains unverified and blocks Phase 1. Historical raw-counter descriptions in docs 003 and 004 remain historical records and are intentionally not rewritten by this prerequisite patch.

## Documentation corrections captured in report 023

The plan now preserves the complete Phase 1 migration inventory and acceptance details:

- Callers include `src/pointer_input.hpp`, the one behavior-neutral `input_capture.cpp` qualification to `input_code::KeyboardCodeLimit`, `tests/pointer_input_test.cpp`, and `tools/catalog_mapping_render_audit.cpp`, as well as the original shared callers/tests. Future Phase 1 must also retain `tools/native_wav_audit.cpp` and `tools/sound_fidelity_probe.cpp` in its migration inventory.
- `KpEqual=117` is required for mapping parity. Unsupported BTN_SIDE (275) and the overflow test remain unsupported; no `MouseSide` support or duplicate code rows are invented. Old predicate/count names are removed rather than aliased. Capture/helper privileges, Linux macros in their adapters, and both wire ABIs stay unchanged.
- Phase 2 owns Unicode decoder handling in both `src/sample_mixer.cpp` and `src/sound_pack.cpp`, plus the Windows saver and POSIX writer retention. Unicode paths, actual dual-toolchain C++23 feature probes, assertions enabled on both toolchains, settings writer failure/crash behavior, hostile-name/reparse coverage, and required-enabled-dependency configure failures are acceptance gates. Required dependencies must fail configuration rather than silently skip. No later-phase work or stubs are accepted.
- Phase 6 reuses the Phase-2 saver; control/tray pure models join the existing `takt_core` only when actually extracted. No second saver, parallel target architecture, or stub models.

These are corrected requirements, not completed implementation or test results.

## Still open

1. Muse's final interactive review response remains unavailable and should remain recorded as limited historical evidence; the user now selects Luna High and permits Gemini High instead. Gemini's static review does not establish compilation/runtime or Linux acceptance.
2. User-controlled Windows restart; then resume native-owned WSL/Arch setup.
3. Integrate only after review; verify the Phase 0 candidate and all applicable privacy/aggregate requirements before Phase 1. Do not advance Phase 1 or Phase 2 in this report.
4. Keep all Linux Release/ASAN/UBSAN/TSAN, profiles, parity, RT/privacy, and live gates open. Phase 1 MSVC header smoke and Phase 2 GCC/MSVC project builds, Unicode/containment matrices, saver crash/failure cases, and actual Windows coverage remain future gates.
5. Preserve historical Linux release status: installed pkgrel 11, pkgrel 12 built but not installed, and next shipping code package pkgrel 13. Historical results in HANDOFF are not fresh evidence.
6. Existing live listening, helper-security, pointer/Fn, and UI checks remain open as described in HANDOFF §6g; this report does not supersede them.
