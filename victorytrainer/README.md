> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

# VIctoryTrainer 2.2.0 preview

See the root README and RELEASE-NOTES.md for the VISE integration, optional data restrictions, and Classy installer.

VIctoryTrainer is a Windows x64 Story Mode trainer for VIctory forks and Classy that support the
ScriptHook VI hosted-start ABI (`victory_on_title_mapped`, ABI 1.7). It is a fork of
[ScriptHook VI](https://github.com/modpapi/scripthook-vi). This checkout is the complete source: upstream
at `78032d4` plus the VIctoryTrainer commits on branch `victorytrainer-2.1.0`. See
[RELEASE-NOTES.md](RELEASE-NOTES.md) for what changed and [NOTICE.md](NOTICE.md) for licences.

The trainer is single-player only and off unless the runtime starts ScriptHook VI. Never install it
into the game folder; the installer refuses to.

## Install a built ZIP

1. Extract `VIctoryTrainer 2.2.0.zip` to an empty folder.
2. Double-click `Install Trainer.cmd`. The installer picks the profile folder in this order:
   1. the folder you give it as an argument;
   2. `VICTORY_SCRIPTHOOK_DIR`;
   3. `%LOCALAPPDATA%\VIctoryTrainer`.

   It backs up any file it replaces into `<profile>\trainer-backups\`.
3. In Classy click **Play with VIctoryTrainer**. Otherwise, set these three variables in the
   process that starts your VIctory runtime:
   - `VICTORY_SCRIPTHOOK=1`
   - `VICTORY_SCRIPTHOOK_DIR=<profile>`
   - `SHVI_EXPERIMENTAL_VEHICLE=1`
4. In offline Story Mode press **F4**. **F3** or **/** searches every page.

The profile layout:

| Under the profile | File |
| --- | --- |
| `shvi\shvi_core.dll` | the core |
| `shvi\plugins\trainer.asi` | the trainer |
| `shvi\natives\1794606036.json` | the native table (NativeDB, CC BY 4.0) |
| `shvi\trainer_vehicle_catalog.txt` | the vehicle catalog |
| `shvi\trainer_settings.txt` | remembered switches and values (written by the trainer, 2.1.4) |
| `shvi\trainer_places.txt` | saved places (written by the trainer, 2.1.4) |

Other plugins in `shvi\plugins` keep working, because the ABI is still 1.7. That includes Classy's
`victory_density.asi`.

## Credits

The waypoint teleport, weapon giving, and the 2.1.4 features (search on every page, remembered
settings, saved places, Skip, Hide HUD, Super strength, Fly) and the 2.1.5 Money page are ported from
Z-ROX by **KLVS and Z-ROX** (GPL-3.0-or-later). See [NOTICE.md](NOTICE.md).

## Build from this source

You need CMake, Visual Studio 2022 (Desktop C++), Python 3.9 or newer and Git.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target shvi_core trainer shvi_trainer_tests shvi_tests --parallel 3
ctest --test-dir build -C Release -R "^(trainer_logic|shvi_tests|sim_.*)$" --output-on-failure
python victorytrainer/tools/make_vehicle_catalog.py . build/trainer_vehicle_catalog.txt
```

The outputs are `build/Release/shvi_core.dll`, `build/shvi/plugins/trainer.asi` and
`nativedb/db/1794606036/native_table_full.json`, which ships as `1794606036.json`.
`victorytrainer/tools/package.py` builds the source and runtime ZIPs and writes their checksums.

## Hosted-start adapter

`host/scripthook_host.rs` is the 2.0.1 adapter for VIctory forks that have no hosted-start loader
yet. Classy already has one.
