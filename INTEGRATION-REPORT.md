> Current development build: **2.2.0-world-editor-preview1**. See [feature report, controls and limitations](WORLD-EDITOR-2.2.0.md). Older preview notes below are historical.

> **Current private preview: 2.2.0-resource-bridge2.** Read `RESOURCE-BRIDGE-HOTFIX.md` at the source root for the current implementation and validation limits. The material below describes earlier previews.

> **Current build: 2.2.0-freecam-guard1.** See `FREECAM-HOTFIX.md` for the new crash guard and live validation limits. Earlier preview notes below are historical.

# VIctoryTrainer 2.2.0 VISE feature bridge preview

The source-based compatibility bridge extends the prior catalog preview. VISE's camera movement mathematics, object transforms, live protagonist resolution, verified prop keys and native-only powers have been adapted to the existing SHVI SDK. The 36 mapped VISE native IDs match the included NativeDB names/IDs; nine unnamed wrappers are explicitly experimental. No additional runtime loader, memory patch, graphics setting change or cruise control. See `VISE-BRIDGE.md` for precise feature scope and controls.

Linux validation: 4,443 fake-host and portable logic checks passed with the local optional catalogs; the complete trainer plugin translation unit compiled as a Linux object. Windows core/plugin compilation, installer execution, actual gameplay, visual behavior and FPS have not been tested. The fake host tests verify native arguments, camera cleanup, movement and object ownership logic, switch refusal and cheat cleanup, not actual game responses.

The personal source variant includes scenario and POI datasets with unconfirmed upstream redistribution rights. The public-source candidate excludes both. Do not publish local-data binaries pending rights verification. Retain all licenses and matching source with any distributed binary.
