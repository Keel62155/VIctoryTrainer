> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

# Freecam guard hotfix 1 (private testing)

The previous 2.2.0 VISE bridge build was compiled and installed successfully on Windows. Its live log identified faults in `CREATE_CAMERA_WITH_PARAMS` (0x564900000688BE9A) and fallback `CREATE_CAMERA` (0x564900005D6739AE). The immediate cause is a native-side null read. The missing resource-container theory remains unproven.

Changes:

- Import the optional VISE 1.0.2.1 resource-container lookup signature under its MIT license. Check for a live, validated script frame in title TLS before calling the resource lookup. Missing/ambiguous signatures and empty containers refuse camera allocation. A probe exception disables the probe for the session.
- No general script tick relocation, TLS writes, forced engine scope or extra VISE loader. Existing ScriptHook VI uses a post-script-call tick, unlike VISE's pre-interpreter dispatch. If it never exposes a live resource context, freecam safely times out after five seconds. This is a crash guard, not a confirmed live freecam repair.
- Add append-only ScriptHook VI plugin ABI 1.8 native-call status. Build and install the matching core, trainer and density plugin together. The hosted-start interface is unchanged. Never interpret a fault's zero return as a valid result and never attempt the old fallback allocation. Stop the camera operation sequence on the first reported native fault and require a restart before another attempt.
- Wait up to five seconds for an eligible script context; only move or clean up an allocated camera when the original resource context is current. If that context is lost during cleanup, restart the game if the view stays stuck. Do not use freecam during missions or cutscenes.
- All other trainer features, catalogs, launcher, runtime and graphics settings are unchanged. Existing installer preserves backups and preferences. Private catalog redistribution caveat still applies.

## Install and test

Close Classy and the game. Extract this ZIP to a new folder and run `BUILD-AND-INSTALL.cmd`. It rebuilds the complete matched trainer and installs into `CLASSY_INSTALL`. Start Classy normally, choose Play with VIctoryTrainer, and check the log for `2.2.0-freecam-guard1` and `VISE camera context guard bound`. In offline free-roam, try Misc > VISE freecam once. If it waits and times out, do not keep retrying: the current tick is not exposing the required script context. A native fault, if one still occurs, locks freecam for that session. Capture the last 150 lines of `CLASSY_INSTALL`.

## Validation

Portable fake-host trainer tests validate missing context, delayed context, context timeout, ownership changes, deferred cleanup, zero handle with success, missing ABI status, failed allocation, failed coordinate read and failed movement. They cannot verify the real game's resource lookup or correct live native ABI. This specific hotfix's Windows core, plugin, installer and gameplay have not been run here. Do not publish the personal-data build.
