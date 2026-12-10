#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Export buildable source without generated outputs, local data or Git metadata."""
import argparse, hashlib, json, re, zipfile
from pathlib import Path
from package import add
ap=argparse.ArgumentParser();ap.add_argument('checkout',type=Path);ap.add_argument('destination',type=Path);ap.add_argument('--personal',action='store_true');a=ap.parse_args()
root=a.checkout.resolve();dest=a.destination.resolve()
if dest==root or root in dest.parents:raise SystemExit('Export must be outside the development tree')
if dest.exists():raise SystemExit('Choose a new destination; existing source exports are preserved')
excluded_dirs={'build','build-personal','dist','target','out','.git','__pycache__','.vs','node_modules'}
private={'samples/trainer/vise/scenario_catalog.hpp','samples/trainer/vise/world_poi_catalog.hpp'}
for p in root.rglob('*'):
 if not p.is_file():continue
 rel=p.relative_to(root);name=rel.as_posix()
 if any(x in excluded_dirs for x in rel.parts) or p.suffix.lower() in {'.log','.pyc','.pdb','.obj','.dll','.asi','.exe','.ilk','.exp','.lib'}:continue
 if name=='compat/classy/third_party/truekeys/assets/keycaps/glyphs.bin':continue
 if name in private and not a.personal:continue
 data=p.read_bytes()
 try:
  text=data.decode('utf-8')
  if p.suffix.lower() in {'.md','.cmd','.txt'}:
   text=re.sub(r'C:\\xu(?:\\[A-Za-z0-9_. -]+)+',r'CLASSY_INSTALL',text)
   text=text.replace(str(root),'SOURCE_ROOT').replace(str(root).replace('\\','/'),'SOURCE_ROOT')
   data=text.encode('utf-8')
 except UnicodeDecodeError:pass
 if name=='BUILD-AND-INSTALL.cmd':
  data=b"""@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "CLASSY_DIR=%~1"
if not defined CLASSY_DIR set /p "CLASSY_DIR=Enter your Classy installation folder: "
if not exist "%CLASSY_DIR%\\Classy.exe" exit /b 1
set "VT_NO_PAUSE=1"
set "VT_PERSONAL=MODE"
call BUILD.cmd
if errorlevel 1 exit /b 1
call "dist\\STAGE\\Install Into Classy.cmd" "%CLASSY_DIR%"
exit /b %errorlevel%
""".replace(b'MODE',b'1' if a.personal else b'0').replace(b'STAGE',b'VIctoryTrainer 2.2.0-Personal-Test-install' if a.personal else b'VIctoryTrainer 2.2.0-install')
 if name=='COLLECT-TRAINER-LOG.cmd':
  text=data.decode('utf-8');text=re.sub(r'set "VT_LOG=.*?"','set "VT_LOG=%~1"',text,count=1)
  text=text.replace('if not exist "%VT_LOG%" (','if not defined VT_LOG set /p "VT_LOG=Enter the profile shvi.log path: "\nif not exist "%VT_LOG%" (');data=text.encode('utf-8')
 target=dest/rel;target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(data)
files={p.relative_to(dest).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(dest.rglob('*')) if p.is_file()}
(dest/'SOURCE-MANIFEST.json').write_text(json.dumps({'version':'2.2.0-world-editor-preview1','scope':'personal testing only; optional catalog rights unconfirmed' if a.personal else 'public source','files':files},indent=2)+'\n',encoding='utf-8')
violations=[]
secret=re.compile(rb'(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,}|-----BEGIN (?:RSA |OPENSSH |EC )?PRIVATE KEY-----)')
for p in dest.rglob('*'):
 if not p.is_file():continue
 data=p.read_bytes();low=data.lower()
 markers=[str(Path.home()).lower(),str(root.parent).lower()+'\\']
 if secret.search(data) or any(m.encode() in low or m.replace('\\','/').encode() in low for m in markers):violations.append(str(p.relative_to(dest)))
if violations:raise SystemExit('Privacy scan needs review: '+', '.join(violations))
archive=Path(str(dest)+'.zip')
with zipfile.ZipFile(archive,'w') as z:
 for p in sorted(dest.rglob('*')):
  if p.is_file():add(z,p.relative_to(dest).as_posix(),p.read_bytes())
with zipfile.ZipFile(archive) as z:assert z.testzip() is None
archive.with_suffix('.zip.sha256').write_text(hashlib.sha256(archive.read_bytes()).hexdigest()+'  '+archive.name+'\n',encoding='ascii')
print(f'Exported {len(files)} source files; privacy markers absent; {dest}; {archive}')
