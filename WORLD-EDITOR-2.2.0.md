# VIctoryTrainer 2.2.0 — World editor preview 1

This preview starts from the supplied Resource Bridge Hotfix 2 source. Its working pre-interpreter owner validation, five-second camera timeout, ordinary plugin tick, money features and Z-ROX integration are retained. There is no second loader, cruise-control import or graphics-runtime change.

## Implemented

- Opt-in mouse-look through the existing VISE freecam; raw relative mouse deltas are consumed once. Existing keyboard controls remain.
- Searchable named object catalog and 64-bit key filtering. Two verified VISE prop presets are bundled; add verified names/keys through trainer_objects.txt. This is not a comprehensive game object database.
- Freecam reticle placement and left-click selection; Shift+click adds to selection. Existing world selection requires a known catalog model and a non-mission entity; ownership/model/mission checks repeat before mutations.
- Up to 256 tracked objects, grouped translations/rotations, grid increments, collision/visibility/freeze, duplicate and owned-object attachments. Borrowed world objects cannot be deleted or have unknown freeze state changed. Linked objects must be detached before deletion.
- Bounded 64-command transform/flag undo/redo, projected RGB axis guides, 20 versioned creation slots. Copy trainer_creation_N.vcreation between profiles to import/export. Files contain model keys, transforms and flags; no pointers or executable content. Loading uses the existing confirmed task spawner, one pending object at a time, with capacity and timeout checks. Invalid imports preserve prior data.
- Original MIT VISE outfit collection operations adapted through the existing same-owner resource callback: eight session snapshots, same-model apply, nearby non-mission NPC outfit copy, explicit release.
- Up to four following companions via resource-context task dispatch. Dismiss clears tasks without deleting NPCs.
- Feature favorites (F7), recent actions and favorite-prioritized global search. Bounded file writes use the existing settings-save cadence.
- ABI 1.10 appends optional expiring input capture and relative mouse functions; older ABI prefixes remain valid. Matching original TrueKeys 0.2.1 host adapter releases synthetic input during trainer capture. The lease expires after 250 ms if a plugin stops updating. Focus loss clears held keys.
- Faulted native hashes stay quarantined for the session even across resolver-cache refreshes. New editor and wardrobe writes stop after native failures rather than repeatedly faulting.

## Controls and manual verification

Open the trainer with F4 in offline Story Mode. Enable experimental features only for explicit testing. Under Spawn, enable World editor controls; under Misc, enable VISE freecam and Freecam mouse look. Enable transformation guides if desired. Close the menu to look/pick. Reopen it for selection transforms, grid and creation controls. F7 favorites the selected feature. New toggles are not restored automatically on launch.

Before trusting a creation: spawn one verified prop, select it, move/rotate, undo/redo, duplicate, attach/detach, save and reload into an empty test area. Verify existing world selection refuses mission objects. Test cancel, despawned handles, full capacity and malformed files. Verify closing the menu/freecam and losing focus restores keyboard, mouse and physical controller gameplay. Then test wardrobe save/apply/release on the same protagonist and companion recruit/dismiss. Do not test new actions in an important mission.

## Limits and blockers

This is a development preview, not a claim that the entire requested Axiom/VISE feature set is finished. New features have automated host/logic coverage but have NOT been verified in gameplay. Earlier gameplay runs hit the physical-memory guard; they do not establish editor or wardrobe correctness or FPS cost.

The gizmos are guides, not draggable axis handles. There is no validated scale native. Undo/redo covers transforms/flags, not spawning/deletion/attachments; attachments clear history and are flattened to world poses in exported creations. Creations include owned objects only. World edits are not automatically restored on exit. A failed grouped native write can leave partial changes; restart rather than retrying blindly.

Outfits are session-owned resources, not portable wardrobe files. Cross-model/gender conversion, full clothing component catalogs and combat bodyguard groups remain blocked by unverified native semantics/16-byte group handles. No new full vehicle customizer, expanded emote pack or cinematic photo editor is claimed; prior vehicle, protagonist, animation and power features are preserved. Catalog-item favorites and trainer gamepad navigation are not newly implemented.

The TrueKeys adapter requires a Classy host already exposing truekeys_classy_start and truekeys_classy_frame. The installer updates an existing compatible app-local truekeys.dll, backing it up; it never installs a stand-in loader. A legacy Classy host without that adapter retains its existing input behavior. Neither a Classy renderer rebuild nor a performance/default change is included.

## Build, install and distribution

Use Visual Studio 2022 C++/Windows SDK, CMake 3.24+, Python 3.9+ with Pillow, and Rust MSVC as pinned by compat/classy/third_party/truekeys/rust-toolchain.toml. BUILD.cmd builds public binaries, tests and the original TrueKeys adapter, then creates the flat release ZIP. Compilation is limited to six jobs. BUILD-PERSONAL.cmd uses a separate build-personal tree and includes the supplied optional catalogs for private testing only. Shader warming is unchanged; use exactly six workers in the game launcher.

Extract the compiled ZIP to a new folder; run Install Into Classy.cmd with your Classy folder, or Install Trainer.cmd with an isolated ScriptHook profile. Payload hashes are verified before writes; changed files are backed up, and settings/unrelated plugins are preserved. Keep the game closed during installation. Backups live under the profile's trainer-backups directory.

The public source/build excludes scenario_catalog.hpp and world_poi_catalog.hpp, whose redistribution terms are unconfirmed. Personal archives containing them must not be published. Preserve all bundled licenses and provide matching source with redistributed GPL binaries.

## Provenance

VISE MIT reference: ba663c0b3eaffed1d8ed703b0bc3ebef80062bab. The wardrobe collection sequence and camera/object helpers reuse upstream implementations, adapted to the existing SHVI SDK and resource owner checks. TrueKeys MIT v0.2.1: 0ef7fcc46ce3454fa9e2535e34c59faba00e7260; Kenney input artwork CC0. Full existing GPL, Z-ROX, NativeDB CC-BY, MinHook, ImGui, Zydis, Zycore, VISE and Kerosene notices are retained in source and consolidated LICENSES.txt in runtime packages.
