"""Asset-only 0.3.8: starting from user-confirmed 0.3.7 VDF changes only stop assets."""
from pathlib import Path
from vdf import read_vdf,write_vdf
from rig import chunks,load_man
import sys
root=Path(__file__).parent
sig,ts,before=read_vdf(sys.argv[1]);files=before.copy();updated={'G2NR_SPRINT-T_RUNL_2_RUN.MAN','G2NR_SPRINT-T_MAGRUNL_2_MAGRUN.MAN','G2NR_SPRINT.MSB'};added={'G2NR_SPRINT-T_RUNR_2_RUN.MAN','G2NR_SPRINT-T_MAGRUNR_2_MAGRUN.MAN'}
assert len(files)==20
for name in updated|added:
 p=('_WORK','DATA','ANIMS','_COMPILED',name);assert (p in before)==(name in updated);files[p]=((root/'sprint-overlay-brake'/name).read_bytes(),before[p][1] if p in before else 32)
for side in ('L','R'):
 for m in ('','MAG'):
  name=f'T_{m}RUN{side}_2_{m}RUN';a=load_man(root/'sprint-overlay-brake'/f'G2NR_SPRINT-{name}.MAN');assert a['frames']==26 and a['fps']==50. and a['next']==f'S_{m}RUN'
oldmsb=before[('_WORK','DATA','ANIMS','_COMPILED','G2NR_SPRINT.MSB')][0];newmsb=files[('_WORK','DATA','ANIMS','_COMPILED','G2NR_SPRINT.MSB')][0];getnames=lambda b:[d.split(b'\n')[0] for k,d in chunks(b) if k in (0xf520,0xf530,0xf540)];assert getnames(newmsb)==getnames(oldmsb)+[b'T_RUNR_2_RUN',b'T_MAGRUNR_2_MAGRUN'];base=set(getnames((root/'extracted/HUMANS.MSB').read_bytes()));assert set(getnames(newmsb))<=base
assert {p[-1] for p in before if before[p]!=files[p]}==updated;assert {p[-1] for p in files if p not in before}==added;assert len(files)==22
out=Path(sys.argv[2]);write_vdf(out,sig,ts,files);b=out.read_bytes();out.write_bytes(b'G2NRSprint 0.3.8 | asset-only dual-foot brake | Gothic II Union'.ljust(256,b'\x1a')+b[256:]);assert read_vdf(out)[2]==files
