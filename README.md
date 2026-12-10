> Current development build: **2.2.0-world-editor-preview1**. See [feature report, controls and limitations](WORLD-EDITOR-2.2.0.md). Older preview notes below are historical.

> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

> **Current build: 2.2.0-freecam-guard1.** See `FREECAM-HOTFIX.md` for the new crash guard and live validation limits. Earlier preview notes below are historical.

# VIctoryTrainer

**Advanced Story Mode customization for GTA VI.**

VIctoryTrainer is an experimental Windows x64 trainer for Classy and compatible VIctory-based runtimes. Built on ScriptHook VI, it brings player, vehicle, weapon, teleportation and world controls together in one in-game menu.

Version **2.2.0 preview** preserves features ported from Z-ROX and its extended "plus5" build by **KLVS and Z-ROX**. These features are integrated into VIctoryTrainer and its modified ScriptHook VI core; a separate Z-ROX installation is not required.

## Features

| Category | Features |
| --- | --- |
| Player | Health, movement, invincibility, super strength, fly and no-clip |
| Vehicles | Searchable vehicle spawner, vehicle controls and personal vehicle registration |
| Weapons | Search by name, group or hash; give weapons and ammunition |
| Teleportation | Waypoint teleport, named saved locations and vehicle teleportation |
| Money | Give cash, fill or maintain wallet, session-only wallet limit override, bank controls and body armour |
| World | Time, weather and game speed controls |
| Interface | Global menu search, remembered settings, HUD controls and experimental cutscene skipping |

Feature availability depends on the game build, runtime and native bindings. Some features remain experimental.

## New in 2.2.0 bridge preview

- Experimental VISE-derived keyboard freecam with speed, FOV and look controls.
- Task-confirmed spawned-object editor with movement, rotation, collision, visibility, freeze, ground placement and deletion.
- Live nearby Jason/Lucia switch; native-only explosive/fire ammo and never-drown toggle. Existing Z-ROX movement powers preserved.
- See [VISE bridge documentation](VISE-BRIDGE.md) for controls, missing features and installation.

## Earlier catalog integration

- Search and spawn 2,319 named NPC models.
- Search 27 Leonida landmark destinations.
- Optional local-only scenario and world POI catalog import (742 scenarios / 2,757 POIs; see licensing note below).
- Known blocked options are hidden; unavailable cutscene and HUD options are hidden rather than presented as functional.
- `BUILD-AND-INSTALL.cmd` builds, packages, and updates the existing Classy bundled trainer with backups.

The new features are experimental and have only been tested against a fake host; successful Linux tests do not establish Windows/game compatibility. This is a partial integration, not the complete VISE trainer. Full VISE loader-dependent features have not been ported. Existing money, vehicle and weapon functionality remains in place.

## Requirements

- Windows x64.
- Classy or a compatible VIctory-based runtime supporting ScriptHook VI's hosted-start ABI 1.7 (`victory_on_title_mapped`).
- A compatible, lawfully obtained copy of GTA VI. The Z-ROX-derived bindings target Xbox build **1.0.2.1** (PE timestamp `1794606036`).
- Offline Story Mode only.

## Installation

### 1. Download the release

Download `VIctoryTrainer 2.2.0.zip` from this repository's **Releases** section. Extract the entire archive into a dedicated folder outside the game directory.

**Important:** Update the complete package, not just `trainer.asi`. Version 2.2.0 uses its matching `shvi_core.dll` and native table for the newly integrated money features. Do not mix old and new core/plugin files or install a second Z-ROX loader for these features.

### 2. Run the installer

Close the game and launcher, then double-click `Install Trainer.cmd` in the extracted folder.

The installer chooses the destination in this order:

1. A profile folder supplied as a command-line argument.
2. The `VICTORY_SCRIPTHOOK_DIR` environment variable, if set in the installer's environment.
3. `%LOCALAPPDATA%\VIctoryTrainer` (default).

It backs up changed files into `trainer-backups` inside the selected profile and leaves unrelated plugins and trainer preferences alone. It rejects game-directory destinations, drive roots and linked paths.

### 3. Launch with Classy

Classy 1.0.1 originally bundled VIctoryTrainer 2.1.5. To replace it with this preview, use `Install Into Classy.cmd` from the built ZIP or `BUILD-AND-INSTALL.cmd` from source. The default target is `CLASSY_INSTALL`; pass another Classy folder as the first argument if necessary. Close Classy and the game first. The installer backs up replaced files. An explicit profile override still takes precedence.

To use or update the standalone installation explicitly, open **Environment Overrides** and enter the full path to the profile created in Step 2, for example:

```ini
VICTORY_SCRIPTHOOK_DIR=C:\Users\YourName\AppData\Local\VIctoryTrainer
```

Replace `YourName` with your Windows username (or use the actual profile path printed by the installer). To find the default full path, run this in PowerShell:

```powershell
Join-Path $env:LOCALAPPDATA 'VIctoryTrainer'
```

Apply the overrides and select **Play with VIctoryTrainer**. This launch option enables ScriptHook VI and experimental vehicle spawning.

Classy checks a valid explicit profile override first, then its bundled `VIctoryTrainer` folder, the last selected profile, and finally the default local-app-data profile. An explicit override ensures that the newly installed copy is used instead of the bundled one.

### 4. Launch with another compatible runtime

Set the following environment variables in the launcher or the process that starts the runtime. This PowerShell example uses the default installer destination:

```powershell
$env:VICTORY_SCRIPTHOOK = '1'
$env:VICTORY_SCRIPTHOOK_DIR = Join-Path $env:LOCALAPPDATA 'VIctoryTrainer'
$env:SHVI_EXPERIMENTAL_VEHICLE = '1'
```

Start your compatible runtime from that same PowerShell session, using its normal launch command. If using another launcher, configure equivalent variables through its own settings instead.

`VICTORY_SCRIPTHOOK_DIR` must point to the **profile folder containing `shvi`**, not to the `shvi` folder itself.

Runtimes without a compatible hosted-start loader require integration work; the trainer is not a universal drop-in ASI for every fork. The source includes a hosted-start adapter in `victorytrainer/host/scripthook_host.rs`.

### Manual installation

If you prefer to install without the script, copy the following files to your chosen profile folder outside the game directory:

```text
VIctoryTrainer/
â””â”€â”€ shvi/
    â”œâ”€â”€ shvi_core.dll
    â”œâ”€â”€ trainer_vehicle_catalog.txt
    â”œâ”€â”€ plugins/
    â”‚   â”œâ”€â”€ trainer.asi
    â”‚   â””â”€â”€ victory_density.asi
    â””â”€â”€ natives/
        â””â”€â”€ 1794606036.json
```

Keep the matching release files together and back up any existing files before replacing them. Use the same profile and launch instructions above.

## Controls

| Key | Action |
| --- | --- |
| F4 | Open the trainer |
| Arrow keys | Navigate menu rows and values |
| Enter | Select or activate |
| Backspace | Go back, or erase text while searching |
| F3 or / | Search across menu pages |
| Esc | Leave search |

## Money page (2.1.5)

Open **F4 â†’ Money** to access wallet and bank management. The new page uses the matching 2.1.5 core and signature-checked Z-ROX bindings for game build 1.0.2.1. Unsupported bindings display `n/a` rather than calling mismatched game code.

The wallet limit override is session-only. Persistence of cash above the normal $20,000 limit after saving has not been established. Back up your saves before experimenting with inventory or bank changes.

## Troubleshooting

- **F4 does nothing:** confirm your runtime supports hosted-start ABI 1.7 and is launching with ScriptHook VI enabled. Check the selected profile and `shvi/shvi.log`.
- **Money features show `n/a`:** verify the game version and matching 2.1.5 core, plugin and native table.
- **The old trainer still opens:** check Classy's profile selection order and explicitly override `VICTORY_SCRIPTHOOK_DIR` to the newly installed profile.
- **Vehicle spawning is unavailable:** confirm `SHVI_EXPERIMENTAL_VEHICLE=1` is set by your launch method.

## Building from source

Install Visual Studio 2022 with **Desktop development with C++**, the Windows SDK, CMake 3.24 or newer, and Python 3.9 or newer. Make sure CMake and Python are available from the command line.

Clone or extract the complete source repository and run:

```cmd
BUILD.cmd
```

The standalone script configures a Windows x64 Release build with the bundled dependencies, compiles the trainer and core, runs the trainer logic tests, generates the vehicle catalog, and verifies the release archive.

Output:

```text
dist\VIctoryTrainer 2.2.0.zip
```

No game installation or Git checkout is required for this standalone build script. For more details see [BUILDING.md](BUILDING.md). Publish the matching source with any distributed binaries.

## Development status

VIctoryTrainer is experimental. The 2.1.5 changes are supported by source analysis, signature checks and unit tests in the development notes, but the new Money page has not yet been fully verified in live gameplay in this port. Compatibility with other runtimes or game versions is not guaranteed.

## Credits and licenses

- [ScriptHook VI](https://github.com/modpapi/scripthook-vi) and its contributors â€” upstream core, SDK and trainer foundation (GPL-3.0-or-later).
- **KLVS and Z-ROX** â€” waypoint, weapon and extended trainer features, including the 2.1.5 Money page (GPL-3.0-or-later).
- NativeDB contributors â€” native metadata, licensed under CC BY 4.0.
- Dear ImGui, MinHook, Zydis and Zycore â€” third-party libraries under their respective licenses.

See [LICENSE](LICENSE), [NOTICE.md](victorytrainer/NOTICE.md) and the bundled license notices for complete attribution. The release ZIP includes the relevant licenses and notices. Previous development notes are available in [victorytrainer/RELEASE-NOTES.md](victorytrainer/RELEASE-NOTES.md).

This independent project is not affiliated with Rockstar Games or Take-Two Interactive. It does not distribute game executables, archives or saves. No license here grants rights to proprietary game content or trademarks. Use only in offline Story Mode.

## Optional local-only catalog data

The public-source candidate omits `scenario_catalog.hpp` and `world_poi_catalog.hpp` because the separate upstream dataset's redistribution terms were not confirmed. To import the exact provided VISE-main snapshot for local testing only, run `python victorytrainer/tools/import_vise_catalogs.py "C:\path\to\VISE-main.zip"` before building. Do not publish the resulting binary with those datasets until their rights are verified. The complete VISE and Kerosene MIT notices are included; see `victorytrainer/NOTICE.md`.
