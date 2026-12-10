# VIctoryTrainer notices and attribution

VIctoryTrainer is a modified version of **ScriptHook VI** (https://github.com/modpapi/scripthook-vi).
Copyright (C) 2026 the ScriptHook VI contributors. Modifications copyright (C) 2026 the VIctoryTrainer authors.

- **Code:** GNU General Public License, version 3 or (at your option) any later version
  (`GPL-3.0-or-later`); see `LICENSE`. It comes with no warranty. The complete corresponding source
  is distributed alongside this build as `VIctoryTrainer-2.2.0-source.zip` (in Classy: the
  `trainer/VIctoryTrainer` folder of the Classy source). The matching source tree used for each build must be retained and distributed with its binaries. The baseline is upstream ScriptHook VI `78032d4` plus the VIctoryTrainer changes.
- **Personal vehicle registration** comes from upstream pull request #11, "Trainer: make the current
  car Jason's personal vehicle". It is reused in `samples/trainer/trainer.hpp` and
  `src/games/gta6/gta6_profile.cpp`, and VIctoryTrainer added the per-character parameter.
- **Waypoint teleport (2.1.2)** is ported from **Z-ROX** 0.2.7 (GPL-3.0-or-later), copyright (C)
  2026 the Z-ROX authors:
  - the teleport and landing logic: `teleport_to_waypoint` and `finish_teleport` in `zrox/src/game.rs`;
  - the waypoint and height-map reads: `zrox-rt/src/engine.rs`;
  - their Xbox 1.0.2.1 addresses and signatures: `zrox-layout/src/game.rs`.

  It is adapted in `samples/trainer/trainer.hpp` and `src/games/gta6/gta6_profile.cpp`.
- **Weapon giving and weapon search (2.1.3)** are ported from **Z-ROX** 0.2.7 (GPL-3.0-or-later),
  copyright (C) 2026 the Z-ROX authors:
  - giving and drawing: `Player::give_weapon` and the arming step in `zrox/src/game.rs`;
  - the catalog and search: `Game::weapons` and `search_weapons` in `zrox/src/catalog.rs`;
  - the inventory, item-registry, text and equip calls: `zrox-rt/src/engine.rs`
    (`weapon_items`, `weapon_exists`, `add_weapon_item`, `find_item`, `draw_item`, `text`);
  - their Xbox 1.0.2.1 addresses, offsets and signatures, and the weapon group order:
    `zrox-layout/src/game.rs`.

  It is adapted in `samples/trainer/trainer.hpp` and `src/games/gta6/gta6_profile.cpp`
  (`namespace zrox::weapons`).
- **2.1.4 features** are ported from the **Z-ROX** extended build "plus5" (Z-ROX 0.2.7 plus the
  community and additions packages), by **KLVS and Z-ROX** (KLVS and the Z-ROX contributors),
  GPL-3.0-or-later. Its notice asks every port to keep it and to credit "KLVS and Z-ROX" in its
  documentation and credits text; the trainer shows that credit under **Settings -> Credits**.
  - Search on every page: the menu search in `crates/zrox/src/menu.rs`;
  - remembered settings and saved places: `crates/zrox/src/storage.rs` and
    `mods/examples/trainer/src/preferences.rs`, `pages.rs`, `more.rs`;
  - the Skip page: `mods/examples/trainer/src/skip.rs` and `crates/zrox/src/cutscene.rs` (anim-scene
    manager, can-skip and skip calls, the opening fast-forward flag);
  - Hide HUD: `more.rs` `hide_hud` and the HUD draw-list layout (`crates/zrox/src/hud.rs`);
  - Super strength: `more.rs` `set_strength` and the jump (run multiplier at ped component 51, offset
    0x1C0; fall damage multiplier);
  - Fly: `mods/examples/trainer/src/lab_player.rs` `fly_velocity`, `eased_velocity`, `hover_pull`;
  - their Xbox 1.0.2.1 addresses and signatures (`crates/zrox-layout`).

  They are adapted in `samples/trainer/trainer.hpp`, `samples/trainer/trainer_main.cpp` and
  `src/games/gta6/gta6_profile.cpp` (`namespace zrox::scenes`, `zrox::hud`, `zrox::run`).
- **The Money page (2.1.5)** is ported from the same Z-ROX "plus5" build, by **KLVS and Z-ROX**
  (GPL-3.0-or-later):
  - Give cash, Fill the wallet, Keep wallet full: `mods/examples/trainer/src/extras.rs`;
  - No wallet limit and Show wallet and bank: `mods/examples/trainer/src/lab_money.rs`;
  - the bank balance: `mods/examples/trainer/src/bank.rs`;
  - giving items, the wallet and bank counts and the bank write: `crates/zrox/src/items.rs` and
    `crates/zrox-rt/src/engine.rs` (`give_items`, `item_count`, `item_count_in_group`,
    `set_count_in_groups`, `item_limits`, `set_item_limit`);
  - their Xbox 1.0.2.1 addresses, the cash container groups and the item limit layout:
    `crates/zrox-layout/src/game.rs`.

  It is adapted in `samples/trainer/trainer.hpp` and `src/games/gta6/gta6_profile.cpp`
  (`namespace zrox::money`).
- **Entity names** come from upstream pull request #8, `entity_names`. **Xbox binding fixes** come
  from upstream pull requests #9 and #10.
- **NativeDB data** (`1794606036.json`, and the vehicle and weapon names derived from
  `nativedb/db/1794606036/names/`): GTA VI NativeDB from
  [ScriptHook VI](https://github.com/modpapi/scripthook-vi), licensed under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See `licenses/NativeDB-CC-BY-4.0.txt`.
  VIctoryTrainer filtered and relabelled the vehicle catalog (`trainer_vehicle_catalog.txt`).
- **2.0.1 weapon and collection labels** were matched against the SaveRift GTA VI weapon catalog
  (GTA.ZONE) and cross-checked against the NotHGM GTA VI hash database, as noted in 2.0.1.
- **Third-party components linked into `shvi_core.dll`** keep their own licenses (see `licenses/`):
  - MinHook (BSD 2-Clause);
  - Dear ImGui (MIT);
  - Zydis (MIT);
  - Zycore (MIT).
- No license here gives rights to GTA VI, its files or third-party trademarks. This package contains
  no game files and no saves.

## 2.2.0 preview: VISE integration

- **VISE** (https://github.com/letilav0/VISE), copyright (c) 2026 letilav0 and contributors, MIT. Imported from the supplied VISE-main source snapshot (not asserted to be release 0.3.2). The `leonida_landmarks.hpp` and `ped_catalog_data.hpp` headers are preserved unchanged in `samples/trainer/vise/`; the scenario invocation sequence is adapted from `plugins/vise-menu/src/trainer.cpp`. See `samples/trainer/vise/LICENSE` (release: `licenses/VISE-MIT.txt`).
- **Kerosene** (https://github.com/ACDevkit/Kerosene), copyright (c) 2026 ACDevkit and the Kerosene contributors, MIT. VISE's ped catalog includes the original Kerosene attribution; retain the full notice `samples/trainer/vise/LICENSE-Kerosene.txt` (release: `licenses/Kerosene-MIT.txt`).
- **shyncf-source** (https://github.com/shyncf-source/gta6-runtime-hashes) is credited by VISE for the world POI and scenario datasets. No declared upstream repository license was identified. These two optional headers are excluded from the public-source candidate; local-testing copies may contain them. Do not publish binaries containing that optional data until its redistribution terms are verified.
- VISE code retains its MIT license; the combined trainer remains GPL-3.0-or-later. Existing ScriptHook VI, KLVS, Z-ROX, NativeDB and third-party notices remain in place. No game files are required by the build.

## VISE feature bridge

`samples/trainer/vise/feature_bridge.hpp` adapts the VISE main snapshot's `plugins/vise-menu/src/trainer.cpp` camera math, object editing, protagonist switching and native-only powers, and `object_ped_catalog.hpp` prop presets, under the included VISE MIT license. The integration code and surrounding trainer are GPL-3.0-or-later. No separate VISE runtime, Windows loader hooks or raw memory patch from VISE is distributed. See root `VISE-BRIDGE.md` for scope and limitations.

The freecam guard also adapts the resource-container lookup pattern from VISE `profiles/1.0.2.1.json` and its script-context check concept from `core/src/core_dll.cpp`, under the included VISE MIT license. The existing SHVI tick and loader are unchanged.

Resource bridge 2 adapts VISE's MIT-licensed `profiles/1.0.2.1.json` interpreter RVA/prologue and `core/src/core_dll.cpp` pre-interpreter callback concept. The integration uses ScriptHook VI's existing MinHook dependency and keeps its ordinary plugin tick unchanged. No VISE second loader is bundled.

## World editor preview 1

The VISE wardrobe collection implementation is adapted from MIT commit ba663c0b3eaffed1d8ed703b0bc3ebef80062bab. TrueKeys MIT v0.2.1 (0ef7fcc46ce3454fa9e2535e34c59faba00e7260) is bundled as complete source with a Classy host adapter and expiring trainer capture. Kenney input artwork is CC0. Runtime LICENSES.txt consolidates the license texts previously stored under licenses/. See WORLD-EDITOR-2.2.0.md for provenance and limitations.
