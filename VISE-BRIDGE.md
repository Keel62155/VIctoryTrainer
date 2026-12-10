> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

> **Current build: 2.2.0-freecam-guard1.** See `FREECAM-HOTFIX.md` for the new crash guard and live validation limits. Earlier preview notes below are historical.

# VIctoryTrainer 2.2.0 — VISE feature bridge preview

The bridge in `samples/trainer/vise/feature_bridge.hpp` uses the supplied VISE main snapshot's camera mathematics, object nudge/rotate logic, live protagonist resolution/swap sequence, verified prop presets, drowning protection and ammo cheat calls. VIctoryTrainer's existing menu calls these functions through ScriptHook VI's typed native wrappers on the existing script fiber. There is no second loader, VISE binary or new raw-memory patch. The VISE MIT license is preserved. Nine unnamed native aliases are classified experimental in trainer-local metadata; all remain subject to the existing host table/build/handler-ID and Story Mode checks. Actual effects remain unverified.

## Use in Story Mode

- **Misc → VISE Freecam**: enable freecam, then close the F4 menu. WASD move, Space/E rise, Ctrl/Q descend, I/K pitch, J/L yaw, Shift faster, Alt slower, R reset roll. FOV, movement speed and look speed can be changed in the existing menu. Stops on invalid/changed player, vehicle entry, movement-mode conflict, camera disappearance or experimental feature disable. No mouse look or player freeze ownership is included. The original VISE camera math is adapted to the existing keyboard feed. Do not use in missions or cutscenes.
- **Spawn → VISE Object Editor**: spawn the supplied VISE verified prop presets or use existing Spawn object actions; wait for task confirmation. The editor only tracks objects from the existing spawn task result, checking the entity type and full model key again on each edit. Select next object; adjust position along X/Y/Z, pitch/roll/yaw, step sizes, freeze, collision, visibility, ground placement or request deferred deletion. Maximum 64 tracked objects per session; no arbitrary world-entity deletion, attach, mouse placement, undo or persistent world editing. Not all spawns are confirmed by the task path, so an object may spawn but not be selectable.
- **Player → Story**: Switch to Jason/Lucia when a live target is ready and within 10 m. Existing Bring second character action is available separately. No forced spawn, model swap or raw story-state patch; no automatic pre-bring/teleport or cross-map switching. Switch calls may be declined; do not use during missions or other gameplay transitions. A game-accepted native call is not proof a switch completed.
- **Player → Abilities**: Never drown uses the VISE flag and restores the original value on normal disable or player change. **Weapons → Ammo**: experimental explosive ammo and fire ammo (native-only subset, without VISE reset-bit patches). Existing Z-ROX Super strength/Fly/No-clip are retained; VISE direct physics hooks, custom super jump and explosive melee/gliding are not added. Cruise control intentionally excluded.
- Experimental new toggles do not auto-enable from saved settings. Turn them off before leaving the game. Unexpected unload, crash, missing natives or game-side transitions can prevent cleanup; back up saves and test in free-roam only.

## Installation

Close Classy and the game. Extract the source and run `BUILD-AND-INSTALL.cmd`. It builds using existing Visual Studio/CMake/Python prerequisites, runs the tests, creates the flat binary ZIP and calls the existing Classy-aware transactional installer, targeting `CLASSY_INSTALL`. Prior files are backed up; no game files or graphics defaults are changed. Remove or update any conflicting `VICTORY_SCRIPTHOOK_DIR` override. The existing runtime and Classy launcher do not need rebuilding for standalone trainer updates. Windows build/installation and actual game behavior have not been tested here.

## Native mapping audit

These identifiers were matched against the provided VISE `natives.hpp`, the supplied ScriptHook VI typed SDK and the included 1.0.2.1 native table. This is not a claim about live behavior or ABI beyond the supplied build.

| VISE name | SHVI wrapper | Handler ID | Argument cells | SHVI confidence |
|---|---|---|---:|---|
| `GET_GAMEPLAY_CAM_COORD` | `GET_GAMEPLAY_CAM_COORD` | `0xf467a691a6acdfdf` | 0 | corroborated |
| `GET_GAMEPLAY_CAM_ROT` | `GET_GAMEPLAY_CAM_ROT` | `0xa7d6a859fdad2d4a` | 1 | corroborated |
| `CREATE_CAMERA_WITH_PARAMS` | `CREATE_CAMERA_WITH_PARAMS` | `0xd81d29f467466460` | 8 | corroborated |
| `CREATE_CAMERA` | `CREATE_CAMERA` | `0x15b993b9a8320786` | 2 | corroborated |
| `DOES_CAM_EXIST` | `DOES_CAM_EXIST` | `0x89b028fbeac52ba8` | 1 | corroborated |
| `SET_CAM_COORD` | `SET_CAM_COORD` | `0x611b6219061182be` | 4 | corroborated |
| `SET_CAM_ROT` | `SET_CAM_ROT` | `0xf52878e69c20597e` | 5 | corroborated |
| `SET_CAM_FOV` | `SET_CAM_FOV` | `0x77262bd6d89991a6` | 2 | corroborated |
| `SET_CAM_ACTIVE` | `SET_CAM_ACTIVE` | `0x9ec7ff3778d6a435` | 2 | corroborated |
| `RENDER_SCRIPT_CAMS` | `RENDER_SCRIPT_CAMS` | `0x1b6bd1b0ccd7ee98` | 6 | corroborated |
| `DESTROY_CAM` | `DESTROY_CAM` | `0x2802aebab1981f49` | 2 | corroborated |
| `CLEAR_FOCUS` | `CLEAR_FOCUS` | `0x1b6c104179335083` | 0 | corroborated |
| `SET_FOCUS_POS_AND_VEL` | `SET_FOCUS_POS_AND_VEL` | `0x99babf1dda091077` | 4 | corroborated |
| `IS_PLAYER_SWITCH_IN_PROGRESS` | `IS_PLAYER_SWITCH_IN_PROGRESS` | `0xad6886e212df34e0` | 0 | corroborated |
| `DOES_ENTITY_EXIST` | `DOES_ENTITY_EXIST` | `0xd1f0e9882bd42914` | 2 | corroborated |
| `GET_ENTITY_COORDS` | `GET_ENTITY_COORDS` | `0x6c660bb25792a0f9` | 3 | verified-medium |
| `SET_ENTITY_COORDS_NO_OFFSET` | `SET_ENTITY_COORDS_NO_OFFSET` | `0x53e25c7adc65ccae` | 8 | corroborated |
| `GET_ENTITY_ROTATION` | `GET_ENTITY_ROTATION` | `0x3cd34b701f635079` | 3 | verified-medium |
| `SET_ENTITY_ROTATION` | `SET_ENTITY_ROTATION` | `0x0121bbe16337ceb2` | 6 | corroborated |
| `FREEZE_ENTITY_POSITION` | `FREEZE_ENTITY_POSITION` | `0x294e68ab82610485` | 3 | corroborated |
| `SET_ENTITY_COLLISION` | `SET_ENTITY_COLLISION` | `0xf6bac47309907df6` | 5 | corroborated |
| `PLACE_OBJECT_ON_GROUND_PROPERLY` | `PLACE_OBJECT_ON_GROUND_PROPERLY` | `0x11df055ca757af15` | 4 | corroborated |
| `DELETE_ENTITY_DEFERRED` | `_0x18DF83E9A16B15F6` | `0x18df83e9a16b15f6` | 2 | unnamed |
| `GET_PLAYER_CHARACTER_HASH` | `VI_GET_PLAYER_CHARACTER_HASH` | `0x6bb683fc651cce47` | 1 | verified-descriptive |
| `GET_PARTNER_PLAYER_CHARACTER_HASH` | `_0xD619914E19AA62DD` | `0xd619914e19aa62dd` | 0 | unnamed |
| `GET_PARTNER_PED` | `VI_GET_SECONDARY_PLAYER_PED` | `0xda47d31e9be29968` | 0 | verified-descriptive |
| `GET_PLAYER_CHARACTER_SWAP_ACTIVE` | `_0xDDDB538E4C474272` | `0xdddb538e4c474272` | 0 | unnamed |
| `IS_PERSISTENT_CHARACTER_ENTITY_READY` | `_0xCD0642905E055F22` | `0xcd0642905e055f22` | 1 | unnamed |
| `QUERY_PERSCHAR_INDEX_FROM_HASH` | `VI_GET_PERSISTENT_CHARACTER` | `0xcff4391aeed220a9` | 1 | verified-descriptive |
| `GET_PERSCHAR_PED_INDEX` | `_GET_PERSCHAR_PED_INDEX` | `0x9351e011ce38f58e` | 2 | guide |
| `IS_PROTAGONIST_PED_READY_FOR_SWITCH` | `_0x317FC19343F91A7B` | `0x317fc19343f91a7b` | 2 | unnamed |
| `CHANGE_PLAYER_TO_PED` | `_0x0AB768C90340657C` | `0x0ab768c90340657c` | 6 | unnamed |
| `PLAYER_ID` | `_0xBE0F39BFDF49C015` | `0xbe0f39bfdf49c015` | 0 | unnamed |
| `SET_EXPLOSIVE_AMMO_CHEAT` | `_0xFC2FB742A0E6A6F3` | `0xfc2fb742a0e6a6f3` | 2 | unnamed |
| `SET_FORCE_PLAYER_CHEAT_FLAG` | `_0x080FFE81EDA3499E` | `0x080ffe81eda3499e` | 2 | unnamed |
| `SET_PED_CONFIG_FLAG` | `SET_PED_CONFIG_FLAG` | `0x40be3b9ce6ec01b3` | 4 | corroborated |
