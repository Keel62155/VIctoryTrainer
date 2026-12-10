> Current development build: **2.2.0-world-editor-preview1**. See [feature report, controls and limitations](WORLD-EDITOR-2.2.0.md). Older preview notes below are historical.

> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

> **Current build: 2.2.0-freecam-guard1.** See `FREECAM-HOTFIX.md` for the new crash guard and live validation limits. Earlier preview notes below are historical.

# VIctoryTrainer 2.2.0 â€” VISE Feature Bridge Preview

Experimental Story Mode build: VISE camera math, spawned-object editing, live nearby protagonist switching, native-only explosive/fire ammo and drowning protection integrated through the existing ScriptHook VI SDK. No second loader. Existing catalogs, trainer UI, Z-ROX and Classy compatibility are retained. Cruise control excluded by request. See `VISE-BRIDGE.md` for controls and limitations. No new VISE memory hooks, full wardrobe, raw superpower hooks, mouse-controlled freecam or unrestricted character switching. Windows compilation, installer execution, live GTA VI behavior and FPS remain unverified.

## Earlier catalog preview

# VIctoryTrainer 2.2.0 â€” VISE Integration Preview

## Added

- Searchable NPC model spawner: 2,319 named, categorized models imported from VISE's Kerosene-derived catalog. Uses the existing ScriptHook VI ped creation path; does not replace the player model.
- Searchable Leonida location menu with 27 landmark presets from VISE. Uses existing streamed teleportation; exit your vehicle first.
- Optional local-testing catalogs: 742 scenarios/emotes and 2,757 world POIs. Scenario calls adapt VISE's native invocation sequence, with existing native capability checks. These datasets are excluded from the public-source candidate because their upstream redistribution terms are unconfirmed.
- Menu and global search entry points; each catalog filters on demand and limits displayed matches to 60, avoiding per-frame catalog scans.
- Blocked options are hidden from menus and global search; unavailable Skip/HUD options are hidden. Existing IDs and implementation remain for diagnostic and compatibility purposes.
- Updated automatic build, ZIP packaging, notices, and a Classy-specific installer with backups.

## Validation and limitations

The existing portable trainer checks and new fake-host menu/action tests passed on Linux. Windows compilation, actual game behavior, FPS, spawn results and teleport destinations are not verified. The release is a preview, not a complete VISE feature merge. That initial catalog-only preview did not include the bridge features described above. Wardrobe, bodyguards, stash management, cruise control, scripting and VFS remain outside scope. Use offline Story Mode only and back up saves. Existing Z-ROX and ScriptHook VI functionality is retained. Do not publish local optional-data builds until rights are established.

## Build and install

Run `BUILD.cmd` to build and create `dist\VIctoryTrainer 2.2.0.zip`. For the known Classy installation, close Classy and the game, then run `BUILD-AND-INSTALL.cmd`. It updates `CLASSY_INSTALL` using the existing transactional installer; an optional first argument selects a different Classy directory. An explicit `VICTORY_SCRIPTHOOK_DIR` override can take precedence over the bundled profile. Backups go in `trainer-backups` under the selected profile. See `NOTICE.md` and the bundled licenses.
