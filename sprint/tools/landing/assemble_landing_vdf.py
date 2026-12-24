"""Merge code VDF and verified original + landing assets. Usage: code.vdf output.vdf"""
from pathlib import Path
from vdf import read_vdf,write_vdf
import sys,struct
root=Path(__file__).parent
sig,ts,files=read_vdf(sys.argv[1])
for p,(data,attr) in files.items():
 assert p[:2]==('SYSTEM','AUTORUN') and p[-1].endswith('.DLL') and data[:2]==b'MZ';o=struct.unpack_from('<I',data,0x3c)[0];assert data[o:o+4]==b'PE\x00\x00' and struct.unpack_from('<H',data,o+4)[0]==0x14c
for where in (root/'sprint-overlay-v10',root/'overlay_assets'):
 for f in where.iterdir():
  p=('_WORK','DATA','ANIMS','_COMPILED',f.name.upper());assert p not in files;files[p]=(f.read_bytes(),32)
assert len(files)==20
out=Path(sys.argv[2]);write_vdf(out,sig,ts,files);b=out.read_bytes();out.write_bytes(b'G2NRSprint 0.3.3 | Y toggle | Gothic II Union'.ljust(256,b'\x1a')+b[256:]);assert read_vdf(out)[2]==files
