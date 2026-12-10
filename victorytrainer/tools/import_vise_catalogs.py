#!/usr/bin/env python3
"""Import optional data for private testing from the exact supplied VISE source snapshot."""
from pathlib import Path
import argparse, hashlib, zipfile
EXPECTED = {'scenario_catalog.hpp': '406c589363edff41f8a73ec25648f6f67f3a8a563bbdb6697d66bb4e69988857', 'world_poi_catalog.hpp': '91988496d37a58f834c0dc0268ba071c6feeabb0894bf2b157c1021ea131d79f'}
parser=argparse.ArgumentParser()
parser.add_argument('archive',type=Path)
a=parser.parse_args()
dest=Path(__file__).resolve().parents[2]/'samples/trainer/vise'
with zipfile.ZipFile(a.archive) as z:
    verified={}
    for name,digest in EXPECTED.items():
        matches=[n for n in z.namelist() if n.endswith('/plugins/vise-menu/src/'+name)]
        if len(matches)!=1: raise SystemExit('Missing or ambiguous '+name)
        data=z.read(matches[0])
        if hashlib.sha256(data).hexdigest()!=digest: raise SystemExit('Snapshot mismatch for '+name+'; no files changed')
        verified[name]=data
    for name,data in verified.items(): (dest/name).write_bytes(data)
print('Imported optional catalogs for local testing. Redistribution rights for the source data are unconfirmed.')
