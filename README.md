# VctoryTrainer

**An in-game GTA VI trainer designed for VIctory-based Xbox Series X|S compatibility layers on Windows.**

VctoryTrainer brings single-player modding and in-game trainer functionality to GTA VI through ScriptHook VI integration. The project aims to support multiple VIctory ports and forks rather than being exclusive to VIctoryUnified.

## Features

- In-game trainer menu accessible with **F4**.
- ScriptHook VI integration.
- Native game function support.
- Player, vehicle and world modification options provided by the upstream trainer.
- No external DLL injector required.
- No Cheat Engine required.
- Optional integration, disabled by default.
- Designed for multiple VIctory forks.
- Keeps original game files untouched.
- Offline Story Mode support.

## Compatibility

| Project | Status |
|---|---|
| VIctoryUnified | Tested and working |
| VIctory-NVIDIA | Not yet tested |
| AnyXboxX | Not yet tested |
| ScarlettPort | Not yet tested |
| Project Neptune | Not yet tested |
| Other VIctory forks | Integration required |

VctoryTrainer is designed to be portable across Windows x64 VIctory-based compatibility layers. Universal compatibility is a development goal.

## Installation

1. Download VctoryTrainer.
2. Follow the included host adapter integration instructions for your VIctory fork.
3. Obtain ScriptHook VI from its official repository.
4. Install the required files into your compatibility layer's installation directory.
5. Enable the trainer using the following launch switch:

```ini
VICTORY_SCRIPTHOOK=1
```

6. Launch GTA VI in Story Mode.
7. Press **F4** to open the trainer.

## Development Roadmap

- [x] ScriptHook VI integration
- [x] Functional in-game F4 trainer
- [x] Reusable host adapter
- [x] Preserve original game files
- [x] Verified offline Story Mode functionality
- [ ] Universal VIctory fork compatibility
- [ ] Simplified installation
- [ ] Player money modification
- [ ] Cash pickup spawning
- [ ] Additional vehicle spawning functionality
- [ ] Expanded trainer options
- [ ] Community-developed mod support
- [ ] Complete performance-overhead testing

## Credits & Acknowledgements

### Keel62155
VctoryTrainer development, integration, testing and maintenance.

### Anh
Special thanks to Anh for helping me discover ScriptHook VI and pointing me in the right direction. His help saved a significant amount of reverse-engineering work and helped make this project possible.

### modpapi — ScriptHook VI
Credit for the original ScriptHook VI framework, native function research, NativeDB and upstream trainer functionality.

https://github.com/modpapi/scripthook-vi

### NitricAcidDev — VIctory-Omega-Fork
Credit for demonstrating ScriptHook VI integration within a VIctory-based runtime.

https://github.com/NitricAcidDev/VIctory-Omega-Fork

### VIctory Developers & Community
Thank you to everyone contributing to VIctory, Xbox-to-PC compatibility, reverse engineering and GTA VI modding.

## Licensing

The VctoryTrainer host adapter is intended to be distributed under the GPL-3.0 license.

ScriptHook VI is a separate third-party project. Its source code, native database and binaries remain subject to their respective authors' terms and are not redistributed with this repository.

## Disclaimer

VctoryTrainer is an experimental project intended exclusively for offline, single-player gameplay.

This project is not affiliated with Rockstar Games, Take-Two Interactive or Microsoft.

No copyrighted game files, proprietary SDKs or game executables are distributed.

Always back up your saves before using experimental mods.

---

**Built for the entire VIctory community, not just one fork.**
