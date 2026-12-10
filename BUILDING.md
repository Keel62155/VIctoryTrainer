# Building VIctoryTrainer 2.2.0

Install Visual Studio 2022 with Desktop development with C++ and Windows SDK, CMake 3.24+, Python 3.9+ with Pillow, and the Rust MSVC toolchain specified in compat/classy/third_party/truekeys/rust-toolchain.toml. C/C++ dependencies are vendored; Rust may download its pinned toolchain/registry dependencies. No Git checkout or game files are needed to compile.

Run BUILD.cmd. It builds the public runtime with at most six jobs, runs core/trainer/editor tests, builds the original TrueKeys adapter and creates dist/VIctoryTrainer 2.2.0.zip. Public mode deliberately excludes two optional catalogs with unconfirmed redistribution rights. Run BUILD-PERSONAL.cmd only with the personal-testing source to preserve those existing local datasets; it uses build-personal and emits a separately named personal-test ZIP. Neither mode changes shader warming. Keep exactly six warming workers in your launcher.

BUILD-AND-INSTALL.cmd accepts the Classy folder as its first argument. Installation verifies payload hashes, backs up replaced files and preserves unrelated plugins/settings. It must not target the original game directory. The standalone Install Trainer.cmd accepts an isolated ScriptHook profile. To verify a release without installing it in your real profile: python victorytrainer/tools/test_install.py "dist/VIctoryTrainer 2.2.0.zip".

See WORLD-EDITOR-2.2.0.md for feature status, provenance and manual checks. The exported source manifest records the exact files. MSVC and Rust paths are remapped and PDBs are not shipped.
