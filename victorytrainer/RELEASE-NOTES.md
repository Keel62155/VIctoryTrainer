> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

> **Current build: 2.2.0-freecam-guard1.** See `FREECAM-HOTFIX.md` for the new crash guard and live validation limits. Earlier preview notes below are historical.

# VIctoryTrainer 2.2.0 — VISE Feature Bridge Preview

Experimental Story Mode build: VISE camera math, spawned-object editing, live nearby protagonist switching, native-only explosive/fire ammo and drowning protection integrated through the existing ScriptHook VI SDK. No second loader. Existing catalogs, trainer UI, Z-ROX and Classy compatibility are retained. Cruise control excluded by request. See `VISE-BRIDGE.md` for controls and limitations. No new VISE memory hooks, full wardrobe, raw superpower hooks, mouse-controlled freecam or unrestricted character switching. Windows compilation, installer execution, live GTA VI behavior and FPS remain unverified.

## Earlier catalog preview

# VIctoryTrainer 2.2.0 — VISE Integration Preview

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

---

# VIctoryTrainer 2.1.5 release notes

2.1.5 adds a **Money** page, ported from Z-ROX's extended build ("plus5") by **KLVS and Z-ROX**. Everything
from 2.1.4 is unchanged.

## Money page

- **Give cash amount** ($1,000 to $10,000,000) and **Give cash**: adds that much to cash on hand. A moment
  later the notice says what really arrived.
- **Fill the wallet**: up to the game's $20,000 limit for cash on hand, or $1,000,000 more while **No
  wallet limit** is on.
- **Keep wallet full**: tops cash on hand back up to $20,000 whenever it drops below.
- **No wallet limit**: cash on hand can go past $20,000, up to $99,999,999. It changes the game's item
  data in memory, not your save, and switching it off puts $20,000 back. It is never remembered between
  sessions. What the game does with more than $20,000 after saving is not known yet (Z-ROX says the same).
- **Show wallet and bank**: cash on hand and the bank balance, as the game counts them.
- **Bank amount** ($100,000, $1,000,000 or $100,000,000), **Add to the bank** and **Take from the bank**:
  change the bank balance the game itself counts (never below $0). Only Jason and Lucia have a bank.
- **Give body armour**: one body armour into the inventory; put it on from there. The game refuses it
  until you have the bag the story gives you.

How it works: cash is an inventory item. Giving goes in the way a pickup adds an item. The bank balance is
the cash stack in the bank's containers; the game's add call only reaches the wallet, so that stack's
count is written, after checking with the game's own count that the stack belongs to the bank.

Needs shvi_core 2.1.5 on game build 1.0.2.1: 8 more Z-ROX sites, all checked against build 1794606036.
On another build the rows show `n/a` and nothing is called.

Not yet checked in game: this is from Z-ROX's source (where Give cash, No wallet limit, Show wallet and
bank and Add to the bank were seen working), the signature check and unit tests.

# VIctoryTrainer 2.1.4 release notes

2.1.4 ports the easy menu-side features of Z-ROX's extended build ("plus5") by **KLVS and Z-ROX**.
Everything from 2.1.3 (weapon giving, waypoint teleport, vehicle spawner) is unchanged.

## New

- **Search on every page.** Press **F3** or **/** on any page (or open **Search all rows** on the first
  page) and type. Rows from every page and from Settings are listed, best match first (exact, then
  starts with, then a word starts with, then contains; a page or section name also matches). Toggles,
  values and buttons work right there. **Backspace** erases, **Esc** goes back.
- **Remembered settings.** Held switches (Invincible, Never wanted, Hide HUD, Auto-skip and so on) and a
  few values (move rate, game speed, weather, ammo type, ...) are saved to `shvi\trainer_settings.txt`
  and switched on again at the next start. Switches that could leave you stuck or change the world
  (freeze, no gravity, no collision, invisible, auto-walk, Fly, No-clip, pause, flee) and the Vehicle,
  Spawn and Teleport pages are never remembered. **Settings -> Remember switches and values** turns
  it off.
- **Saved places** (Teleport -> Saved places). **Save this spot** asks for a name (type it, Enter
  saves; empty gives "PLACE n"). **Enter on a place** picks what Enter does: Go there (your vehicle
  comes along), Rename or Delete. Up to 64 places, kept in `shvi\trainer_places.txt`.
- **Skip page.**
  - **Skip cutscene** skips the cutscene playing, the way holding the skip button does (only once the
    game allows it).
  - **Auto-skip cutscenes** does that as soon as each one becomes skippable.
  - **Cutscenes playing now** says how many are playing.
  - **Fast-forward the opening scenes** is the game's own switch that plays a new game's opening at
    100 times speed (remembered once set).
- **Hide HUD** (Misc -> Screen and sound) takes the HUD and minimap off the screen until switched off.
- **Super strength** (Player -> Movement): sprint twice as fast, **Space** jumps high and forward, no
  fall damage.
- **Fly (jetpack)** (Player -> Movement), on foot: **W A S D** fly where the camera looks, **Space** up,
  **Ctrl** or **C** down, **Shift** faster. Let go and you hover in place. Gravity, ragdoll and fall
  damage come back when it is off. It waits while you sit in a vehicle or No-clip is on.
- **Settings -> Credits** names KLVS and Z-ROX.

## Not ported

- Skip mission and skip checkpoint: Z-ROX does them by patching mission script bytecode.
- Skipping the intro movies: a hook in the video player at start-up.
- Z-ROX's key bindings page.
- Fly's stop short of walls and roofs (Z-ROX probes collision; here Fly only stops above the ground).

## Needs shvi_core 2.1.4 on game build 1.0.2.1

Skip, Hide HUD and Super strength's run speed use new shvi_core natives bound from Z-ROX's
signature-checked sites (all 14 match build 1794606036). On another build those rows show `n/a` and
nothing is called. Fly, saved places, search and remembered settings use ordinary natives.

Not yet checked in game: this is from Z-ROX's source, the signature check and unit tests.

# VIctoryTrainer 2.1.3 release notes

2.1.3 adds **Weapons → Search and give weapons**, Z-ROX's weapon giving. Everything else, including
the waypoint teleport and the vehicle spawner, is unchanged from 2.1.2.

## Using it

1. Open the trainer (**F4**), then **Weapons → Search and give weapons**.
2. Type to filter as you type, like the vehicle search. It matches:
   - the weapon's name;
   - its group (Pistol, Rifle, SMG, Melee, ...);
   - its hash, with or without `0x` (four hex digits or more).

   **Backspace** erases, **Esc** goes back.
3. Use the arrow keys to pick a result, then press **Enter**. The menu closes. The weapon goes into
   your inventory with full ammo of its own type and is drawn into your hand. A notice at the top left
   says what happened.

Rows show the weapon's group, `owned` for weapons you carry, and the hash in the footer. Each time the
page opens, the list is read from the game's own item registry, so it has every weapon item the game
defines, unique ones included, with the names the game shows. **Show hidden weapons in search** (off by
default) also lists the three weapon items the game hides from players.

## How it works

This is Z-ROX's `Player::give_weapon` and its arming step, run through ScriptHook VI:

1. The weapon is queued into the inventory the way a pickup adds one. The ammo is the game's maximum for
   that weapon (`GET_MAX_AMMO`), or 250, as in Z-ROX, if the game gives none.
2. Once the item shows up in the inventory (a moment later), the player is allowed to hold weapons and
   the item is drawn with the equip request Z-ROX uses.
3. When the weapon is in hand, the game's own refill tops up its ammo type and clip.

Differences from Z-ROX, for safety:

- **No duplicates.** Giving a weapon you already carry would add a second copy to the inventory, so a
  weapon you have is drawn and refilled instead.
- **No overfilled slots.** The game lets you carry only a few weapons of each kind. A weapon with no
  free slot is refused with "No free slot for …: drop a weapon of that kind first". Nothing is changed.
- **One request at a time.** Up to eight requests queue, and the same weapon can't be queued twice.
  A character switch drops the request.
- The inventory calls run on the main story script's thread when it ticks, else after 0.75 s on the
  trainer's own tick thread. Every game read and call is guarded.

Five new natives in `shvi_core.dll`:

| Native | What it is |
| --- | --- |
| `VI_WEAPON_CATALOG` | Z-ROX's item-registry walk (`weapon_items`), marking hidden and carried weapons |
| `VI_WEAPON_NAME` | the game's display name (`ItemDef_GetNameLabel` + `TEXT_GET_STRING`) |
| `VI_GIVE_WEAPON` | Z-ROX's `add_weapon_item`, after the duplicate and free-slot checks |
| `VI_DRAW_WEAPON` | Z-ROX's `enable_weapons` + `draw_item` |
| `VI_HAS_WEAPON_ITEM` | Z-ROX's `find_item` |

- They use Z-ROX's 16 addresses for Xbox 1.0.2.1 and are bound only if all 16 match Z-ROX's signature
  bytes. The 1.0.2.1 exe matches all of them (checked read-only).
- `shvi.log` shows "gta6: Z-ROX weapon sites: all 16 bound" at start.
- Without them (another game build), the page still lists the trainer's own named weapons but says
  giving is unavailable.

## Input

- While either search page (vehicle or weapon) is open, the game's movement, camera, action, vehicle,
  phone and pause controls are held off, so typing doesn't move or act.
- When a search closes, the game controls stay off until the keys you were holding are released (at
  most one second). The Enter or Esc that closed it never reaches the game, and nothing stays held.

Not yet checked in game: this is from Z-ROX's source, the signature check and unit tests.

# VIctoryTrainer 2.1.2 release notes

2.1.2 replaces **Teleport → To map waypoint** with Z-ROX's waypoint teleport, which is known to work
in game. The menu item looks the same. Everything else is unchanged from 2.1.1.

## How it works

This is Z-ROX's `teleport_to_waypoint` and `finish_teleport`, run through ScriptHook VI:

1. It reads the marker's x and y.
2. It moves you straight to 10 m above the terrain there, using the game's height map. If the height
   map has nothing yet, it uses 1,000 m. Because you are already there, the game loads the area around
   you.
3. On every frame it asks for collision there and probes down from 50 m above that height. As soon as
   the probe hits ground, it puts you 1 m above it.
4. If no ground loads within 5 seconds, it leaves you where you are and logs
   "the ground didn't load in time". Z-ROX does the same.

Differences from Z-ROX:

- It also works while you're driving. Your vehicle moves with you in it. Z-ROX asks you to get out
  first.
- The landing keeps going while the trainer menu is open.

Two pieces needed game access that no script native gives, so `shvi_core.dll` now has them as
natives. There is no separate injector.

| Native | What it is |
| --- | --- |
| `VI_GET_WAYPOINT` | Z-ROX's waypoint-manager read |
| `VI_GET_TERRAIN_HEIGHT` | Z-ROX's height-map function |

- Both use Z-ROX's addresses for Xbox 1.0.2.1. They are bound only when the game's code there matches
  Z-ROX's signature bytes; the 1.0.2.1 exe matches.
- If they are not bound, the trainer falls back to `IS_WAYPOINT_ACTIVE` / `_GET_WAYPOINT_COORDS` and
  `GET_APPROX_HEIGHT_FOR_POINT`.
- Z-ROX's ground probe is the function behind `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD`, so that native
  is used as it is.
- `shvi.log` shows "gta6: Z-ROX waypoint sites: … bound" at start.

# VIctoryTrainer 2.1.1 release notes

2.1.1 fixes **Teleport → To map waypoint**. Everything else is unchanged from 2.1.0, below.

Three things went wrong in 2.1.0. They are all from a real session's log.

| 2.1.0 log line | Cause | 2.1.1 |
| --- | --- | --- |
| "waypoint requires the player on foot with no active teleport" | 2.1.0 refused to teleport from a vehicle. | It moves your vehicle with you in it, like the other teleports. |
| "waypoint timed out waiting for the destination scene" | Opening the menu paused the request, but the 15-second timer kept running. | Time in the menu no longer counts, and the limit is now 30 seconds of loading. |
| "waypoint scene loaded but no safe ground was found" | The map marker has no height, so the trainer asked for "safe ground" at your current height. That call returned nothing usable. | It finds the ground height under the marker with `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD`, probing down from 1,500 m. You land 1 m above the highest surface there, which can be a roof. |

If no ground has streamed in 4 seconds after the scene loads, the trainer holds you frozen
100 m above the marker so collision loads around you, and keeps probing. If it still finds
nothing within the 30 seconds, it puts you back where you started and unfreezes you.

On foot, the old safe-ground lookup is still a fallback when the ground probe finds nothing.

Not yet checked in game: these fixes are from the log and unit tests (`trainer_logic`, now
3,745 checks).

# VIctoryTrainer 2.1.0 release notes

Base: upstream ScriptHook VI `78032d4` (GPL-3.0-or-later), with the VIctoryTrainer 2.0.1 edits
reapplied on top (commit `5e58783`) and the 2.1.0 work in commit `41f3ba0` and later.
2.0.1 was built on upstream `57b1946`.

## New

- **Make current vehicle my personal vehicle** (Vehicle → Personal vehicle). This is upstream
  PR #11's registration, reused as is. It is the same feature id (`veh.jasonpersonal`) and the
  same script functions: the story vehicle service's garage grant (`0x0E8E47D1:0x3B079C`, with the
  story grant cost) and its tracking callback (`0x3A1A82`). The trainer reports success only after
  the game's own equipped serial and tracked serial both name the car. Ownership is **not**
  simulated by clearing the stolen or tracker flags.
- **Check my personal vehicle** (Vehicle → Personal vehicle). It runs the same lookups read-only and
  never sends the garage grant. Use it after loading a save or restarting the game to confirm the
  registration persisted.
- **Spawn vehicle as my personal vehicle** (Spawn → Models). It spawns the selected catalog model,
  seats you in it once it appears, then runs the registration above on that vehicle. One request
  runs at a time, and the trainer reports when the vehicle never appears or you could not be
  seated. It needs the vehicle-spawn opt-in (`SHVI_EXPERIMENTAL_VEHICLE=1`, which the launcher's
  **Play with VIctoryTrainer** sets).
- **Put me in spawned vehicles** (Spawn → Models). When this toggle is on, the trainer seats you in
  each vehicle you spawn.
- **Persistence.** The registration goes through the game's own garage service, the same one the
  shop uses, so the game's save keeps it. The trainer stores nothing of its own. Wait for
  "...personal vehicle is now this vehicle." before saving.
- **Lucia (opt-in, untested).** Upstream supports Jason only. 2.1.0 adds
  `VI_GET_STORY_VEHICLE_SERVICE(character)` and `VI_GET_STORY_VEHICLE_ITEM_SERIAL(item, character)`
  to shvi_core. They are upstream's two helpers with the protagonist as a parameter, and Jason's
  natives are now wrappers that behave as before. They accept only Jason or Lucia. They return
  nothing unless the game's own data names that character: the service's current character and
  the garage item's owner. When Lucia is not supported, the actions stop with a message before
  anything is sent. They stay off until **Settings → Lucia personal vehicle (untested)** is on.
  The opt-in is separate because the experimental-features switch starts on. **Nobody has tested
  this path in game. Back up your save first.**
- **Vehicle spawning.**
  - A vehicle request the engine refuses immediately is retried on later ticks, up to 30 times.
    Peds and objects were already retried this way. A task-pin failure still ends the attempt.
  - Spawn-and-seat and spawn-and-register are asynchronous follow-ups driven per tick, with
    timeouts, rather than blocking calls.
  - The story-service natives keep upstream's main-story-VM tick gating
    (`g_wantStoryTick`, kept from upstream).
- **Vehicle catalog.**
  - 327 named vehicles (2.0.1 had 197). The extra names come from upstream's entity-name table
    (`nativedb/db/1794606036/names/vehicles.tsv`, PR #8), joined with upstream's model list.
  - Labels are `model (Display Name)`, so search matches either one.
  - Rows that are not vehicles (animation paths, ped bounds) and display strings that are unrelated
    text labels are filtered out by `victorytrainer/tools/make_vehicle_catalog.py`.
  - All 197 2.0.1 models are kept with the same 64-bit keys.
- **Weapon labels.** The "Knife" entry is now "Hunting Knife", which is the game's own text in
  `weapons.tsv`. The other 2.0.1 labels already matched, or were more specific than the table
  (for example the golf clubs).
- **Upstream fixes included by the rebase:**
  - PR #10, Xbox native binding: 21 natives with long prologues now bind correctly (`vi_script.h`).
  - PR #9, math natives: quaternion inputs are preserved.
  - PR #11's `ScriptCallDetour` depth fix.
  - PR #13, PS5 work: shared code only. The PS5 target is not built here.
  - The native table (`1794606036.json`) is byte-identical to 2.0.1's and to the one in the AIO
    test install, so the binding fixes are in `shvi_core.dll` code, not in the table.
- **Launcher.** The launcher's **Play with Z-ROX** button is now **Play with VIctoryTrainer**. It
  finds the trainer profile and starts the game with `VICTORY_SCRIPTHOOK=1`,
  `VICTORY_SCRIPTHOOK_DIR=<profile>` and `SHVI_EXPERIMENTAL_VEHICLE=1`. See HANDOFF.md.

## Kept from 2.0.1

Every 2.0.1 feature was carried over by reapplying its hash-verified edits:

- vehicle search (type to filter, Page Up/Down);
- weapon spawning and labels;
- loadout search and largest-loadout;
- restricted weapon controls;
- map waypoint teleport;
- keyboard navigation (queued input, Esc, Backspace);
- the menu design;
- "Mark as owned, not stolen".

Mapping to the names in the request:

- **Tracker removal** is "Mark as owned, not stolen" (`veh.own`). It is unchanged, and it is
  separate from the new personal-vehicle registration.
- **Movement fixes** are the Player → Movement section. The separate Z-ROX movement-fix project was
  not part of VIctoryTrainer 2.0.1 and is not touched here.

## Verified

- `trainer_logic`: 3,720+ checks, including new tests for:
  - the read-only status check, which never sends the grant;
  - the Lucia opt-in gate, and that every story lookup passes Lucia's hash;
  - spawn → seat → register;
  - spawn-and-seat;
  - the timeouts.
- `shvi_tests`: 88 tests, including upstream's PR #10 binding tests.
- `natives_header_current`.
- The simulator runs the real `trainer.asi`.
- Static checks against the AIO pipeline-test install:
  - exports and imports;
  - ABI 1.7;
  - the hosted-start entry point.

## Not verified

- No in-game test: launching the game was not authorised.
- Lucia's path has never run in the game.
- Persistence across save, reload and restart is the game's own garage behaviour and was not
  observed here.
