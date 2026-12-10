# Validation — December 10, 2026

Development build: 2.2.0-world-editor-preview1. Baseline: supplied Resource Bridge Hotfix 2. Builds are MSVC x64 Release with static CRT, six jobs maximum; shader warming was not run or changed.

- Full public build and all 41 CTest tests passed after final code and MSVC path-remapping corrections.
- Public trainer: 5,029 checks, zero failed. Personal trainer: 5,035 checks, zero failed (six additional optional catalog checks).
- Core: 88 tests / 547 checks, zero failed. World editor: 432 checks, zero failed. Personal core/trainer/editor CTest selection: 3/3 passed.
- Original TrueKeys adapter release compiled successfully. Upstream atomic API deprecation warnings remain; no claim of full TrueKeys Rust test coverage.
- Both ZIPs passed flat extraction, payload hash verification, backup, idempotence, unrelated-file preservation, tamper refusal and destination traversal refusal tests in temporary profiles.
- Personal-test payload installed into the dedicated Classy trainer profile with an automatic previous-file backup. Installed payload hashes matched. All 10 unrelated existing profile files were verified unchanged.
- The dedicated legacy Classy installation has no app-local TrueKeys DLL. Its renderer and input runtime were left untouched. The optional input adapter is included for Classy hosts already exposing its start/frame ABI; it is not a substitute loader for the legacy host.
- Packaged PE files scanned for known source-workspace and user-profile path markers in ASCII and UTF-16. No such markers found after enabling deterministic MSVC path mapping. PDB/debug files are excluded.

No new-feature in-game verification or FPS benchmark was completed. Earlier world-loading attempts hit physical-RAM guards. User confirmation covers the baseline resource bridge/freecam, not the new editor, attachments, wardrobe or companion behavior. Controller, mouse-release and TrueKeys capture behavior require manual gameplay checks. See WORLD-EDITOR-2.2.0.md for explicit feature limits and the test checklist.

Source export excludes Git metadata, build outputs, temporary logs, user saves/settings/caches, generated glyph expansion and executable dependencies. Authored default configs, vendored open-source code/licenses and compressed authored icon assets remain necessary build inputs. Public export also omits the two optional datasets whose redistribution rights are unconfirmed. Personal data-containing archives must remain private.
