# VIctoryTrainer 2.2.0-resource-bridge2 (private experimental build)

## Why freecam was still unavailable

The live guard1 log showed three five-second timeouts without invoking camera creation. The earlier bridge's ordinary post-script-call tick had no live resource container. VISE's supplied main-source interpreter hook instead dispatches before `scrThread_interp`, with the current script frame still live. This build adapts that timing into a separate bounded resource callback rather than relocating ordinary trainer, density or third-party plugin ticks.

## Actual changes

- Win64 ScriptHook VI ABI 1.9 adds an optional one-shot, non-yielding resource callback. The Xbox 1.0.2.1 profile verifies the documented VISE interpreter RVA and exact 19-byte prologue inside an executable section before installing a MinHook detour. The existing resource lookup, emulated title TLS reader and live-frame validation remain required. A shared tick gate prevents simultaneous use of the native invoker by this callback and the existing ordinary tick. Resource requests expire after 500 ms unless refreshed by the trainer. Only eligible live resource containers can dispatch; ordinary offline/readiness guard remains in force and mode is checked again before the callback. No forced TLS writes, invented VM state, VISE second loader or online support.
- Freecam requests allocation, movement and cleanup from that callback. Creation still validates each native result; no crashing fallback allocation. Subsequent work is restricted to the same resource container. Pending start expires after 5 seconds; lost owner triggers bounded cleanup and explicit restart warning. An invalid or changed player, vehicle or switch state cancels creation. The camera cannot be claimed to work until the live callback and native sequence are tested on Windows. If camera rendering was partially changed and a fault occurs, restart to restore it.
- Protagonist switch uses the same deferred path, validates current ped, partner existence, distance and switch state, and stops its sequence at the first failed native. Still requires the other protagonist to be spawned and nearby; no forced model swaps or mission manipulation. A failed native locks switching for that session.
- Object movement and rotation stop if transform reads fail. Collision/visibility, freeze and deletion report failed calls instead of blindly continuing; edits remain limited to task-confirmed tracked objects. Object task spawning itself is unchanged.
- Never-drown and native-only ammo powers now stop on failed getters/setters and lock until restart rather than repeating a fault every frame. A previously applied effect can require a restart if cleanup itself fails.
- Menu input discards gameplay Enter/numpad navigation while closed, and suppresses auto-repeat for menu-open/select keys. This addresses the repeated `key select -> menu closed` lines and unintended repeated toggles seen in the log. Search navigation remains.
- No cruise control, new graphics features, mouse-look implementation, or unrelated launcher changes. Existing catalogs, Z-ROX features, settings and matched core/trainer packaging remain. The hosted-start ABI used by Classy is unchanged; the plugin API is append-only. Older third-party plugins can still use their original API prefix, but this trainer needs the matching new core.

## Install / test

1. Close Classy and GTA VI. Extract to a NEW folder. Run `BUILD-AND-INSTALL.cmd`. It builds with MSVC, runs the trainer logic test, packages the matching core/trainer/density plugin and backs up/replaces the bundled profile in `CLASSY_INSTALL`.
2. Run the old test Classy, not your newer personal launcher. Select **Play with VIctoryTrainer**, load a safe offline free-roam save, wait until the player is fully controllable. Do not test during missions/cutscenes.
3. F4 > Misc > VISE freecam, enable once, wait for status, close F4. WASD, Space/E, Ctrl/Q, IJKL look, Shift/Alt speed. Reopen F4 and disable. If there is no eligible context or a fault, do not keep retrying; run `COLLECT-TRAINER-LOG.cmd` in the source folder. It saves a diagnostic text file and copies it to clipboard.
4. Test the other imports one at a time AFTER freecam is disabled/cleaned up. Do not overwrite a save while experimenting with switching.

## Validation

- Portable fake-host trainer tests: 4,506 checks, zero failed, including manually deferred dispatch, same-owner filtering, cancellation, timeout, invalid ped after enqueue, lost owner and native fault chains. These fake-host checks do not emulate the game's interpreter or validate the actual Windows hook.
- Debug Linux simulator trainer, engine and three selected CTest checks (`trainer_sim`, `sim_trainer_menu`, `engine_unit`) pass. Full workspace tests are not claimed.
- Windows/MSVC compilation, the hook's real resource lookup, in-game freecam, protagonist switching and other imported native behaviors remain UNVERIFIED. The prior guard1 built and ran on the user's PC, but that does not validate this revision.
- Private catalogs contain scenario/world-location data with unconfirmed redistribution rights. Do not publish this personal-testing archive or the generated binary ZIP. VISE MIT and other required credits/licenses are preserved.
