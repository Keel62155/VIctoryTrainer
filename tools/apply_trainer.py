"""Apply the VIctoryTrainer changes and prepare names from a local ScriptHook VI checkout."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def confined_file(root, relative):
    path = (root / relative).resolve(strict=True)
    if root not in path.parents or not path.is_file():
        raise ValueError(f"Not a file within the checkout: {relative}")
    return path


def apply_edits(root, spec):
    revision = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if revision != spec["revision"]:
        raise ValueError(f"Expected ScriptHook VI revision {spec['revision']}, got {revision}")

    updates = []
    for relative, metadata in spec["files"].items():
        path = confined_file(root, relative)
        raw = path.read_bytes()
        canonical = raw.replace(b"\r\n", b"\n")
        digest = sha256(canonical)
        if digest == metadata["after"]:
            continue
        if digest != metadata["before"]:
            raise ValueError(f"{relative} has local changes. Use an unmodified checkout.")
        lines = canonical.decode("utf-8").splitlines(keepends=True)
        for edit in reversed(metadata["edits"]):
            start = edit["index"]
            lines[start : start + edit["remove"]] = [line + "\n" for line in edit["insert"]]
        replacement = "".join(lines).encode("utf-8")
        if sha256(replacement) != metadata["after"]:
            raise ValueError(f"Reconstructed source did not match the tested version: {relative}")
        if b"\r\n" in raw:
            replacement = replacement.replace(b"\n", b"\r\n")
        updates.append((path, replacement))

    for path, data in updates:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".victorytrainer-", delete=False) as temp:
            temp.write(data)
            temporary = Path(temp.name)
        try:
            temporary.replace(path)
        finally:
            temporary.unlink(missing_ok=True)
        print(f"Updated {path.relative_to(root)}")
    if not updates:
        print("The VIctoryTrainer edits are already applied.")


def prepare_catalog(root, shvi_dir):
    source = confined_file(root, "samples/trainer/trainer_models_vehicles.txt")
    named = {}
    for line in source.read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([^#;].*?)\s+0x([0-9a-fA-F]{16})", line.strip())
        if match:
            name, key = match.groups()
            named[key.upper()] = name
    if not named:
        raise ValueError("No named vehicles were found in the local catalog.")
    entries = sorted(named.items(), key=lambda entry: entry[1].casefold())
    payload = "# Locally generated vehicle catalog\n" + "".join(f"{label}  0x{key}\n" for key, label in entries)
    shvi_dir.mkdir(parents=True, exist_ok=True)
    output = shvi_dir / "trainer_vehicle_catalog.txt"
    if output.exists() and output.read_text(encoding="utf-8") != payload:
        raise ValueError(f"{output} already exists with different content. Keep it or choose a new trainer profile.")
    if not output.exists():
        with output.open("x", encoding="utf-8", newline="\n") as stream:
            stream.write(payload)
    print(f"{len(entries)} named vehicles in {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    apply = commands.add_parser("apply")
    apply.add_argument("checkout", type=Path)
    catalog = commands.add_parser("catalog")
    catalog.add_argument("checkout", type=Path)
    catalog.add_argument("shvi_dir", type=Path)
    args = parser.parse_args()
    root = args.checkout.resolve(strict=True)
    if args.command == "apply":
        manifest = Path(__file__).with_name("vehicle-trainer-edits.json")
        apply_edits(root, json.loads(manifest.read_text(encoding="utf-8")))
    else:
        prepare_catalog(root, args.shvi_dir.resolve())


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
