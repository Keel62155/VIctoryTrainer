# Third-party sources

VIctoryTrainer's C/C++ dependencies, exported unchanged at the commits that
`trainer/VIctoryTrainer/CMakeLists.txt` pins, so `BUILD.cmd` builds the trainer without
downloading anything. Each keeps its own licence file.

| Folder | Project | Commit | Licence |
| --- | --- | --- | --- |
| `imgui` | [Dear ImGui](https://github.com/ocornut/imgui) v1.93.0 (without `examples/`) | `c1aaac65e896a45f81f47a4d68f9959e0f86c859` | MIT (`imgui/LICENSE.txt`) |
| `minhook` | [MinHook](https://github.com/TsudaKageyu/minhook) v1.3.4 | `c3fcafdc10146beb5919319d0683e44e3c30d537` | BSD 2-Clause (`minhook/LICENSE.txt`) |
| `zycore` | [Zycore](https://github.com/zyantific/zycore-c) v1.5.2 | `0b2432ced0884fd152b471d97ecf0258ff4d859f` | MIT (`zycore/LICENSE`) |
| `zydis` | [Zydis](https://github.com/zyantific/zydis) v4.1.1 | `a2278f1d254e492f6a6b39f6cb5d1f5d515659dc` | MIT (`zydis/LICENSE`) |
