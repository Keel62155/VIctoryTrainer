#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Packages VIctoryTrainer: a runtime ZIP (runtime files at the root) and a source ZIP, with SHA256SUMS.txt.

  python victorytrainer/tools/package.py <checkout> <build dir> <FetchContent _deps dir> <output dir>

The runtime ZIP holds only what the trainer needs plus the legally required notices: no game files, no saves,
no build trees. The source ZIP is `git archive` of HEAD (the commit the binaries were built from).
"""
import argparse, hashlib, subprocess, sys, zipfile
from pathlib import Path

VERSION = "2.2.0"
FIXED_TIME = (2026, 12, 5, 0, 0, 0)  # stable entry dates, so a rebuild with the same inputs gives the same ZIP


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def add(z, name, data):
    info = zipfile.ZipInfo(name, FIXED_TIME)
    info.compress_type = zipfile.ZIP_DEFLATED
    info.external_attr = 0o644 << 16
    z.writestr(info, data)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("checkout", type=Path)
    ap.add_argument("build", type=Path)
    ap.add_argument("deps", type=Path)
    ap.add_argument("out", type=Path)
    a = ap.parse_args()
    src, bld, deps, out = (p.resolve() for p in (a.checkout, a.build, a.deps, a.out))
    out.mkdir(parents=True, exist_ok=True)
    if subprocess.run(["git", "-C", str(src), "status", "--porcelain"], capture_output=True, text=True).stdout.strip():
        sys.exit("The checkout has uncommitted changes: commit first, so the source ZIP matches the binaries.")
    head = subprocess.run(["git", "-C", str(src), "rev-parse", "--short", "HEAD"], capture_output=True, text=True,
                          check=True).stdout.strip()

    sys.path.insert(0, str(src / "victorytrainer" / "tools"))
    import make_vehicle_catalog
    catalog, count, _ = make_vehicle_catalog.build(src)

    vt = src / "victorytrainer"
    runtime = {
        "shvi_core.dll": (bld / "Release" / "shvi_core.dll").read_bytes(),
        "trainer.asi": (bld / "shvi" / "plugins" / "trainer.asi").read_bytes(),
        "victory_density.asi": (bld / "shvi" / "plugins" / "victory_density.asi").read_bytes(),
        "Install Into Classy.cmd": (vt / "Install Into Classy.cmd").read_bytes(),
        "licenses/VISE-MIT.txt": (src / "samples/trainer/vise/LICENSE").read_bytes(),
        "licenses/Kerosene-MIT.txt": (src / "samples/trainer/vise/LICENSE-Kerosene.txt").read_bytes(),
        "1794606036.json": (src / "nativedb" / "db" / "1794606036" / "native_table_full.json").read_bytes(),
        "trainer_vehicle_catalog.txt": catalog.encode("ascii"),
        "Install Trainer.cmd": (vt / "Install Trainer.cmd").read_bytes(),
        "LICENSE": (src / "LICENSE").read_bytes(),
        "NOTICE.md": (vt / "NOTICE.md").read_bytes(),
        "licenses/NativeDB-CC-BY-4.0.txt": (src / "nativedb" / "db" / "LICENSE").read_bytes(),
        "licenses/MinHook-LICENSE.txt": (deps / "minhook-src" / "LICENSE.txt").read_bytes(),
        "licenses/DearImGui-LICENSE.txt": (deps / "imgui-src" / "LICENSE.txt").read_bytes(),
        "licenses/Zydis-LICENSE.txt": (deps / "zydis-src" / "LICENSE").read_bytes(),
        "licenses/Zycore-LICENSE.txt": (deps / "zycore-src" / "LICENSE").read_bytes(),
    }
    rt = out / f"VIctoryTrainer-{VERSION}-win64.zip"
    with zipfile.ZipFile(rt, "w") as z:
        for name, data in runtime.items():
            add(z, name, data)
    # The same files unzipped, for local installs and scans.
    staged = out / f"VIctoryTrainer-{VERSION}-win64"
    for name, data in runtime.items():
        p = staged / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)

    sz = out / f"VIctoryTrainer-{VERSION}-source.zip"
    subprocess.run(["git", "-C", str(src), "archive", "--format=zip", f"--prefix=VIctoryTrainer-{VERSION}/",
                    "-o", str(sz), "HEAD"], check=True)

    sums = out / "SHA256SUMS.txt"
    lines = [f"{sha256(p)} *{p.name}" for p in (rt, sz)]
    lines += [f"{hashlib.sha256(d).hexdigest()} *{rt.name}:{n}" for n, d in runtime.items()]
    sums.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    print(f"commit {head}; {count} vehicles in the catalog")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
