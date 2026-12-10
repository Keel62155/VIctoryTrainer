"""Restore the original, authored upstream glyph asset and build its icon movie."""
from pathlib import Path
import hashlib, subprocess, sys, zlib
root = Path(__file__).resolve().parents[1] / 'third_party' / 'truekeys'
asset = root / 'assets/keycaps/glyphs.bin'
raw = zlib.decompress(asset.with_suffix('.bin.zlib').read_bytes())
if not asset.exists() or asset.read_bytes() != raw:
    asset.write_bytes(raw)
print('TrueKeys glyph asset SHA256:', hashlib.sha256(raw).hexdigest())
subprocess.run([sys.executable, str(root/'tools/build_icon_library.py')], check=True)
