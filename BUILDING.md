# Build VIctoryTrainer 2.1.5

This standalone source snapshot was extracted from the supplied Classy 1.0.1 source archive. The original trainer source and vendored dependencies are unchanged.

On Windows x64, install Visual Studio 2022 (Desktop development with C++ and Windows SDK) and CMake 3.24 or newer. Run `BUILD.cmd` from this folder to configure with the included third-party sources, build the core, trainer and density plugin, and run the trainer logic test. It does not install anything into the game or produce a release ZIP.

See [VIctoryTrainer's README](victorytrainer/README.md), [release notes](victorytrainer/RELEASE-NOTES.md) and [notices](victorytrainer/NOTICE.md) for usage, packaging and attribution. The vendored dependency versions are listed in [third_party/README.md](third_party/README.md); paths in that document refer to the original Classy layout. The original upstream README is retained.

The Windows build must be verified locally; the source archive has not been compiled during extraction.
