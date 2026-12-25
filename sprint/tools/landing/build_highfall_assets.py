"""Append two isolated moving fall clips; leave prior landing assets unchanged."""
from highfall import *
from fix_landing_runtime import fix_man
import shutil,hashlib
assets=root/'mocap_assets_036';assets.mkdir(exist_ok=True)
oldassets=root/'mocap_assets';msb=list(chunks((oldassets/'G2NR_SPRINT_LAND.MSB').read_bytes()));buf=b''.join(chunk(k,b) for k,b in msb[:-3]);ln=lambda s:s.encode('ascii')+b'\n'
for f in oldassets.iterdir():
 if f.suffix!='.MSB':shutil.copyfile(f,assets/f.name)
for mode in ('','MAG'):
 seq=np.load(root/f'highfall_{mode or "BASE"}.npz')['land'];an=f'T_G2NR_FALL_2_{mode}RUNL';next_=f'S_{mode}RUNL';tmp=root/f'{an}.MAN';pack(an,next_,seq,tmp);dest=assets/f'G2NR_SPRINT_LAND-{an}.MAN';fix_man(tmp,dest);tmp.unlink()
 buf+=chunk(0xf520,ln(an)+struct.pack('<I',1)+ln(next_)+struct.pack('<2f',.05,.12)+ln('M.')+ln('G2NR_SPRINT_LAND.ASC')+ln('F')+struct.pack('<II3f',0,len(seq)-1,50.,0.,1.))
 buf+=chunk(0xf5a0,struct.pack('<I',2))
 for frame in (3,16):buf+=chunk(0xf5a2,struct.pack('<I',frame)+ln('RUN')+struct.pack('<2f',1000.,1.))
 buf+=chunk(0xf5af,b'')
 a,decoded=decode(dest);assert a['frames']==49 and a['fps']==50 and a['next']==next_
 incoming=normalize(decode(src/'HUMANS-S_FALLDN.MAN')[1][0]);run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN')[1];assert np.max(np.abs(decoded[0]-incoming))<.021;assert np.max(np.abs(decoded[-1,1:]-run[0,1:]))<.021
 assert np.min(np.diff(decoded[:,0,2,3]))>0; print(an,'entry max error',np.max(np.abs(decoded[0]-incoming)),'exit speed',np.diff(decoded[-2:,0,2,3])[0]*50)
newmsb=buf+b''.join(chunk(k,b) for k,b in msb[-3:]);(assets/'G2NR_SPRINT_LAND.MSB').write_bytes(newmsb)
assert list(chunks(newmsb))[:len(msb)-3]==msb[:-3];assert list(chunks(newmsb))[-3:]==msb[-3:]
for f in oldassets.iterdir():
 if f.suffix!='.MSB':assert f.read_bytes()==(assets/f.name).read_bytes()
print('preserved original MAN clips and MDH, MSB has only four appended animation/event sections')
