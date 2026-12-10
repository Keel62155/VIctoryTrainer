# TrueKeys 0.2.1 integration provenance

Upstream: https://github.com/FiveNine/truekeys, tag v0.2.1, commit
0ef7fcc (the full pinned identity is recorded in the release provenance).
License: MIT; assets/kenney/License.txt covers the CC0 input artwork.

The supplied Windows stand-in DLL is not installed into the game. Classy builds
the same original controls, contextual action and glyph implementations as a
non-stand-in DLL, adding an explicit host-start ABI, an application-local data
directory and physical-controller arbitration. Classy's old synthetic input and
prompt hooks are bypassed while it owns input. Native controller readings remain.

The dual-device icon library retains controller stick artwork at the original
IDs and puts upstream keyboard/mouse stick artwork at additional IDs. The
original TrueKeys action-to-keycap mappings are reused. No game assets are shipped.

The original glyphs.bin is stored losslessly compressed as glyphs.bin.zlib to
keep source files under 640 KiB. scripts/prepare-truekeys.py restores it before
compilation. Other upstream runtime files are preserved with the adapter changes
documented above. No installer code or game FidelityFX DLL is redistributed.

Classy keeps neutral pad readings advancing while TrueKeys is active. Upstream
TrueKeys steps on the game input thread from the pad writer; change-only neutral
readings otherwise starve that hook. Pad history remains bounded and the legacy
keyboard-to-pad mappings stay disabled. Physical controller data is preserved.

## Startup input correction
The initial cadence-only change was insufficient in user testing: the pad-writer
hook still never entered the controls frame step. The explicit adapter now feeds
TrueKeys from title-facing GameInput current/history reads on the calling game
thread, with Classy's actual 256-byte virtual-key snapshot. The host worker
never runs game control code. The snapshot lock is released before callbacks;
TrueKeys coalesces nearby reads and disables its old pad-writer frame callback
in this adapter mode. Original action mapping, native key aliases and glyph
resolution remain in use. The new truekeys_classy_frame export is mandatory,
preventing an older DLL from being silently paired with the corrected runtime.
