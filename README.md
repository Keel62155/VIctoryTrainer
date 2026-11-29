# VIctoryTrainer

A Windows x64 Story Mode trainer integration for VIctory forks that support the ScriptHook VI hosted-start ABI. The adapter and the trainer changes are included as source. Build the pinned ScriptHook VI checkout locally.

## Features

- F4 opens the trainer in offline Story Mode.
- Vehicle spawning uses the pinned core's vehicle-specific script wrapper. Enable it for a session with `SHVI_EXPERIMENTAL_VEHICLE=1`. The trainer accepts one pending spawn request at a time.
- The locally generated catalog supplies 197 readable model names. The spawner still uses each model's full 64-bit key. Unknown vehicles show a short ID, and your existing `trainer_models.txt` is retained.
- **Equip weapon** shows readable English labels for 45 catalog entries and keeps the original weapon hashes. The unresolved entry is labeled **Unknown weapon 0x6AF53031**. Display labels are matched against the [SaveRift GTA VI weapon catalog](https://github.com/SaveRift/SaveRift-Ecosystem/blob/main/ecosystem/plugins/gta-vi/data/entities/weapons.json) (GTA.ZONE), with names cross-checked against the [NotHGM GTA VI hash database](https://github.com/NotHGM/gta6-hash-database).
- **Give weapon collection** has readable labels for 30 of 31 entries. The remaining ID is shown as **Unknown collection 0xF739D07E**. Labels track the matched tokens in the [GTA VI hash database](https://github.com/NotHGM/gta6-hash-database), and the original selection order and IDs are retained.
- **Spawn > Search vehicles** filters the catalog as you type a model name or hex ID. Arrow keys move through the results, Enter selects the vehicle for **Spawn vehicle: listed model**, Backspace erases a character, and Esc returns to Spawn.
- Experimental Mode starts On. It can be turned off in Settings. Actions marked Blocked remain blocked.
- **To map waypoint** uses a queued destination load and an engine safe-ground check before moving the player. It is experimental and works on foot. Select it from **F4 > Teleport**. A valid selection closes the menu automatically, and the 15-second timer starts when the destination begins loading. The trainer log distinguishes a scene load timeout from a loaded scene with no safe ground.

The vehicle spawner was confirmed in the local hosted build. Trainer logic tests cover the waypoint queue, successful and invalid ground checks, cancellation and cleanup. The new waypoint path has not been tested in-game.

## Loadout-based weapon grants

Use **Equip weapon** to choose a weapon, then **Find loadout for selected weapon**. The trainer applies collections one at a time, allowing five seconds for each to update the inventory. It stops at the first collection that grants the selected weapon. If no collection grants it, the trainer reapplies the largest loadout it observed, when one was found.

**Apply largest loadout** compares the weapon IDs before and after each collection. It requests the largest observed loadout among collections that added at least one listed weapon. If none did, the trainer reports that without reapplying a collection. It replaces your current weapons, and a complete scan takes about two and a half minutes. **Stop loadout search** stops the scan and keeps the current loadout. The trainer log records the result. These actions use the collection native, with the new scan logic tested against a mock host.

## Restricted weapon controls (experimental)

In offline Story Mode, open **F4 > Weapons > Allow restricted weapon controls** and close the trainer menu. The toggle starts Off and the trainer reapplies the four control actions while the local player is on foot and the trainer menu is closed. Turn it Off to stop applying the override. The feature is subject to the existing Experimental Mode setting and native availability checks.

This targets locks on weapon wheel, quick equip, aim and fire inputs. It leaves NPC invulnerability and mission logic alone. Test it at the specific area or with the NPC that originally blocked you. Gameplay has not been verified.

## Build the trainer locally

You need Git, Python 3.9 or newer, CMake and Visual Studio 2022 with the C++ desktop workload. Run the following from the root of this package.

```powershell
git clone https://github.com/modpapi/scripthook-vi.git script-hook-local
git -C script-hook-local checkout --detach 57b1946d1a72ef055766ac76f2145151ee53feb6
python tools/apply_trainer.py apply script-hook-local
cmake -S script-hook-local -B script-hook-local/build -G "Visual Studio 17 2022" -A x64
cmake --build script-hook-local/build --config Release --target shvi_core trainer shvi_trainer_tests --parallel 6
ctest --test-dir script-hook-local/build -C Release -R "^trainer_logic$" --output-on-failure
```

Use a fresh checkout for the edits. The tool verifies the revision and source hashes before patching.

## Stage the files outside the game folder

Create a separate profile folder, then place the locally built files as follows.

| Under the trainer profile | Local build input |
| --- | --- |
| `shvi/shvi_core.dll` | `script-hook-local/build/Release/shvi_core.dll` |
| `shvi/plugins/trainer.asi` | `script-hook-local/build/shvi/plugins/trainer.asi` |
| `shvi/natives/1794606036.json` | `script-hook-local/nativedb/db/1794606036/native_table_full.json` |

Generate the optional names from that checkout into your profile.

```powershell
python tools/apply_trainer.py catalog script-hook-local "D:\VIctoryTrainer\shvi"
```

In the same process that launches your compatible VIctory runtime, set the environment variables below.

```cmd
set "VICTORY_SCRIPTHOOK=1"
set "VICTORY_SCRIPTHOOK_DIR=D:\VIctoryTrainer"
set "SHVI_EXPERIMENTAL_VEHICLE=1"
```

Start Story Mode, open **F4 → Spawn**, select a model, and use **Spawn vehicle: listed model**. The trainer's local log is `shvi/shvi.log`. The adapter is off until explicitly enabled, and ScriptHook VI's offline guard applies to all trainer actions.

## Integrate a VIctory fork

A fork with an existing hosted-start loader can use it as-is. To add support, put [scripthook_host.rs](src/scripthook_host.rs) beside the runtime loader entry point and include it as `#[cfg(windows)] mod scripthook_host;`. Once the title image is mapped and its imports are bound, call the adapter before entering title code.

```rust
crate::scripthook_host::start(
    title_dir,
    image.base(),
    image.info().size_of_image as u64,
    image.info().timestamp,
);
```

The supported Xbox Series image has PE timestamp `1794606036`. Validate hosted startup and stability on each fork.

## Licensing

The adapter and changes in this package are GPL-3.0-or-later. See [LICENSE](LICENSE). The [pinned ScriptHook VI source](https://github.com/modpapi/scripthook-vi/tree/57b1946d1a72ef055766ac76f2145151ee53feb6) is obtained separately. Its CC BY 4.0 notice covers the NativeDB data. This archive contains the adapter and authored edits. Build the upstream core and trainer locally and generate the model catalog from your checkout.
