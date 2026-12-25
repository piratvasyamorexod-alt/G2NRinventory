"""Merge only verified code, the original 0.3.5 assets, and known-ID V5 clips."""
from pathlib import Path
from vdf import read_vdf,write_vdf
from rig import chunks
import sys,struct
root=Path(__file__).parent
sig,ts,files=read_vdf(sys.argv[1])
for p,(data,attr) in files.items():
 assert p[:2]==('SYSTEM','AUTORUN') and p[-1].endswith('.DLL') and data[:2]==b'MZ';o=struct.unpack_from('<I',data,0x3c)[0];assert data[o:o+4]==b'PE\x00\x00' and struct.unpack_from('<H',data,o+4)[0]==0x14c
for where in (root/'sprint-overlay-v10',root/'mocap_assets',root/'nativefall_assets_037'):
 for f in where.iterdir():
  p=('_WORK','DATA','ANIMS','_COMPILED',f.name.upper());assert p not in files;files[p]=(f.read_bytes(),32)
assert len(files)==20
baseNames={d.split(b'\n')[0] for k,d in chunks((root/'extracted/HUMANS.MSB').read_bytes()) if k in (0xf520,0xf530,0xf540,0xf550,0xf560)}
for p,(d,_) in files.items():
 if p[-1].endswith('.MSB'):
  names={b.split(b'\n')[0] for k,b in chunks(d) if k in (0xf520,0xf530,0xf540)}
  assert names<=baseNames,(p,names-baseNames)
  if 'FALL' in p[-1]:assert names=={b'T_FALLDN_2_RUNL'}
out=Path(sys.argv[2]);write_vdf(out,sig,ts,files);b=out.read_bytes();out.write_bytes(b'G2NRSprint 0.3.7 | Y toggle | Gothic II Union'.ljust(256,b'\x1a')+b[256:]);assert read_vdf(out)[2]==files
