"""Build the verified S_JUMP-based, two-support landing overlay."""
from retarget_mocap import *
from contact_refine_v2 import fix_contact
import shutil
assets=root/'mocap_assets';assets.mkdir(exist_ok=True)
name='G2NR_SPRINT_LAND';orig=list(chunks((old/'G2NR_SPRINT.MSB').read_bytes()));buf=b''
for key,data in orig[:5]:
 if key==0xf100:data=data.replace(b'G2NR_SPRINT.MDS',name.encode()+b'.MDS')
 buf+=chunk(key,data)
_,jump=decode(src/'HUMANS-S_JUMP.MAN')
for mode in ('','MAG'):
 _,run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN');seq=fix_contact(transition(run,jump,selected='balanced',magic=mode=='MAG',runtime=True),run)
 # Both contacts are real. Use the existing native RUN event, not an
 # added audio file. Native fall, acrobatics and stationary land aren't
 # overridden and retain their original animations and damage handling.
 an=f'T_JUMP_2_{mode}RUNL';next_=f'S_{mode}RUNL';ln=lambda s:s.encode('ascii')+b'\n'
 buf+=chunk(0xf520,ln(an)+struct.pack('<I',1)+ln(next_)+struct.pack('<2f',.10,.06)+ln('M.')+ln('G2NR_SPRINT_LAND.ASC')+ln('F')+struct.pack('<II3f',0,len(seq)-1,50.,0.,1.))
 buf+=chunk(0xf5a0,struct.pack('<I',2))
 for frame in (1,22):buf+=chunk(0xf5a2,struct.pack('<I',frame)+ln('RUN')+struct.pack('<2f',1000.,1.))
 buf+=chunk(0xf5af,b'')
 test=pack(an,next_,seq,assets/f'{name}-{an}.MAN')
 # The model's actual incoming native hold matches the authored first pose.
 incoming=jump[0].copy();incoming[0,0,3]=incoming[0,2,3]=0.;assert np.max(abs(seq[0]-incoming))<.0001
 assert np.max(abs(test[-1,1:]-run[0,1:]))<.02
 print(an,'frames',len(seq),'root end speed',np.diff(seq[-2:,0,2,3])[0]*50)
buf+=b''.join(chunk(k,b) for k,b in orig[-3:]);(assets/f'{name}.MSB').write_bytes(buf);shutil.copyfile(old/'G2NR_SPRINT.MDH',assets/f'{name}.MDH')
