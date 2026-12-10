#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Extract and test installer preservation, backups, hash failure and traversal refusal."""
import argparse, hashlib, json, subprocess, tempfile, zipfile
from pathlib import Path
ap=argparse.ArgumentParser();ap.add_argument("archive",type=Path);a=ap.parse_args()
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest().upper()
with tempfile.TemporaryDirectory(prefix="vt-installer-") as tmp:
 root=Path(tmp);stage=root/"payload";stage.mkdir();profile=root/"profile"
 with zipfile.ZipFile(a.archive) as z:
  assert z.testzip() is None and all("/" not in n and "\\" not in n for n in z.namelist());z.extractall(stage)
 old=profile/"shvi/plugins/trainer.asi";old.parent.mkdir(parents=True);old.write_bytes(b"old trainer")
 sentinels={profile/"shvi/plugins/unrelated.asi":b"other plugin",profile/"shvi/trainer_settings.txt":b"user settings",profile/"saves/slot1":b"save"}
 for p,b in sentinels.items():p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(b)
 def install(ok):
  r=subprocess.run(["powershell.exe","-NoProfile","-ExecutionPolicy","Bypass","-File",str(stage/"Install-Trainer.ps1"),"-Profile",str(profile)],capture_output=True,text=True)
  assert (r.returncode==0)==ok,r.stdout+r.stderr
 install(True)
 manifest=json.loads((stage/"trainer-install.json").read_text())
 for e in manifest["Files"]:
  if e["Scope"]=="Profile":assert sha(profile/e["Target"])==e["SHA256"]
 for p,b in sentinels.items():assert p.read_bytes()==b
 backups=list((profile/"trainer-backups").rglob("trainer.asi"));assert len(backups)==1 and backups[0].read_bytes()==b"old trainer"
 install(True);assert len(list((profile/"trainer-backups").rglob("trainer.asi")))==1
 payload=stage/"trainer.asi";original=payload.read_bytes();payload.write_bytes(original+b"tampered");install(False);payload.write_bytes(original)
 first=manifest["Files"][0];first["Target"]="../escaped.dll";(stage/"trainer-install.json").write_text(json.dumps(manifest));install(False);assert not (root/"escaped.dll").exists()
 for p,b in sentinels.items():assert p.read_bytes()==b
 print("PASS: flat extraction, payload hashes, replaced-file backup, idempotence, user-data preservation, tamper rejection, traversal rejection")
