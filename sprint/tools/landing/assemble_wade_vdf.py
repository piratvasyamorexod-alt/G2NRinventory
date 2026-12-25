"""Since 0.3.8, only the sprint DLL and five new WADE resources may change."""
from pathlib import Path
from vdf import read_vdf,write_vdf
from rig import chunks
import sys,struct,hashlib
root=Path(__file__).parent
sig,t,base=read_vdf(sys.argv[1]);_,_,code=read_vdf(sys.argv[2]);files=base.copy()
key=('SYSTEM','AUTORUN','G2NRSPRINT.DLL')
assert key in code and key in base
def machine(d):
 assert d[:2]==b'MZ';o=struct.unpack_from('<I',d,0x3c)[0]
 assert d[o:o+4]==b'PE\0\0'
 return struct.unpack_from('<H',d,o+4)[0]
assert machine(code[key][0])==machine(base[key][0])==0x14c
files[key]=(code[key][0],base[key][1])
new={p.name for p in (root/'wade_assets').iterdir()}
assert new=={'G2NR_SPRINT_WADE.MDH','G2NR_SPRINT_WADE.MSB','G2NR_SPRINT_WADE-S_WALKWL.MAN','G2NR_SPRINT_WADE-T_WALK_2_WALKWL.MAN','G2NR_SPRINT_WADE-T_WALKWL_2_WALK.MAN'}
for f in (root/'wade_assets').iterdir():
 k=('_WORK','DATA','ANIMS','_COMPILED',f.name);assert k not in base;files[k]=(f.read_bytes(),32)
assert len(base)==22 and len(files)==27
assert {p for p in base if files[p]!=base[p]}=={key}
out=Path(sys.argv[3]);out.parent.mkdir(parents=True,exist_ok=True)
write_vdf(out,sig,t,files);b=out.read_bytes()
out.write_bytes(b'G2NRSprint 0.4.0 | V5 forward wading | Gothic II Union'.ljust(256,b'\x1a')+b[256:])
assert read_vdf(out)[2]==files
print('27 resources; all previous assets and Union DLL unchanged; new code Win32 and three existing native IDs.')
