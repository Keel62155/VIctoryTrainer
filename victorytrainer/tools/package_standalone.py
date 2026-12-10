#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Flat, hash-verified release; public catalog mode is enforced, not inferred."""
import argparse,hashlib,json,zipfile
from pathlib import Path
from package import add
from make_vehicle_catalog import build as make_catalog
VERSION="2.2.0"
def main():
    ap=argparse.ArgumentParser();ap.add_argument("checkout",type=Path);ap.add_argument("build",type=Path);ap.add_argument("out",type=Path);ap.add_argument("--personal",action="store_true");a=ap.parse_args()
    src,bld,out=(p.resolve() for p in (a.checkout,a.build,a.out));out.mkdir(parents=True,exist_ok=True)
    cache=(bld/"CMakeCache.txt").read_text(encoding="utf-8")
    if not a.personal and "SHVI_PUBLIC_CATALOGS:BOOL=ON" not in cache:raise SystemExit("Public release requires SHVI_PUBLIC_CATALOGS=ON")
    vt=src/"victorytrainer";tk=src/"compat/classy/third_party/truekeys"
    paths={"shvi_core.dll":bld/"Release/shvi_core.dll","trainer.asi":bld/"shvi/plugins/trainer.asi","victory_density.asi":bld/"shvi/plugins/victory_density.asi","1794606036.json":src/"nativedb/db/1794606036/native_table_full.json","truekeys.dll":src/"build/truekeys/release/truekeys_runtime.dll"}
    data={n:p.read_bytes() for n,p in paths.items()}
    for n in ("shvi_core.dll","trainer.asi","victory_density.asi","truekeys.dll"):
        if not data[n].startswith(b"MZ"):raise SystemExit("Not a Windows executable: "+n)
    catalog,count,_=make_catalog(src);data["trainer_vehicle_catalog.txt"]=catalog.encode("ascii")
    legal={"VIctoryTrainer GPL":src/"LICENSE","Attribution":vt/"NOTICE.md","NativeDB CC-BY-4.0":src/"nativedb/db/LICENSE","MinHook":src/"third_party/minhook/LICENSE.txt","Dear ImGui":src/"third_party/imgui/LICENSE.txt","Zydis":src/"third_party/zydis/LICENSE","Zycore":src/"third_party/zycore/LICENSE","VISE":src/"samples/trainer/vise/LICENSE","Kerosene":src/"samples/trainer/vise/LICENSE-Kerosene.txt","TrueKeys":tk/"LICENSE","Kenney Input CC0":tk/"assets/kenney/License.txt"}
    data["LICENSES.txt"]=("VIctoryTrainer - required licenses and attribution\n"+"".join("\n========== "+n+" ==========\n"+p.read_text(encoding="utf-8-sig")+"\n" for n,p in legal.items())).encode("utf-8")
    targets={"shvi_core.dll":"shvi/shvi_core.dll","trainer.asi":"shvi/plugins/trainer.asi","victory_density.asi":"shvi/plugins/victory_density.asi","1794606036.json":"shvi/natives/1794606036.json","trainer_vehicle_catalog.txt":"shvi/trainer_vehicle_catalog.txt","LICENSES.txt":"LICENSES.txt"}
    entries=[{"File":n,"Target":t,"Scope":"Profile","SHA256":hashlib.sha256(data[n]).hexdigest().upper()} for n,t in targets.items()]
    entries.append({"File":"truekeys.dll","Target":"truekeys.dll","Scope":"ClassyInput","SHA256":hashlib.sha256(data["truekeys.dll"]).hexdigest().upper()})
    data["trainer-install.json"]=(json.dumps({"Version":VERSION,"Scope":"personal-testing" if a.personal else "public","Files":entries},indent=2)+"\n").encode("utf-8")
    for n in ("Install Trainer.cmd","Install Into Classy.cmd","Install-Trainer.ps1"):data[n]=(vt/n).read_bytes()
    name="VIctoryTrainer "+VERSION+("-Personal-Test" if a.personal else "")
    stage=out/(name+"-install");stage.mkdir(parents=True,exist_ok=True)
    for n,b in data.items():(stage/n).write_bytes(b)
    archive=out/(name+".zip")
    with zipfile.ZipFile(archive,"w") as z:
        for n,b in data.items():add(z,n,b)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None and set(z.namelist())==set(data)
        assert all("/" not in n and "\\" not in n for n in z.namelist())
        assert all(z.read(n)==b for n,b in data.items())
    (out/(name+".sha256")).write_text(hashlib.sha256(archive.read_bytes()).hexdigest()+"  "+archive.name+"\n",encoding="ascii")
    print(f"{count} vehicles; {len(data)} flat payload files; {archive}")
if __name__=="__main__":main()
