"""Replace only the two existing sprint stop clips and their MSB entries.
No external animation ID or additional overlay is introduced.
"""
from landing import *
from fix_landing_runtime import fix_man
import shutil
assets=root/'sprint-overlay-brake';assets.mkdir(exist_ok=True)
ln=lambda s:s.encode('ascii')+b'\n'
for f in old.iterdir():
 if f.name not in ['G2NR_SPRINT-T_RUNL_2_RUN.MAN','G2NR_SPRINT-T_MAGRUNL_2_MAGRUN.MAN','G2NR_SPRINT.MSB']:shutil.copyfile(f,assets/f.name)
for side,m in [(s,m) for s in ('L','R') for m in ('','MAG')]:
 q=np.load(root/f'brake_{"right_" if side=="R" else ""}{m or "BASE"}.npz');seq=q['stop'];name=f'T_{m}RUN{side}_2_{m}RUN';next_=f'S_{m}RUN';tmp=root/f'{name}-tmp.MAN';pack(name,next_,seq,tmp);target=assets/f'G2NR_SPRINT-{name}.MAN';fix_man(tmp,target,blend_in=.10,blend_out=.10);tmp.unlink();
 d=[]
 for k,b in chunks(target.read_bytes()):
  if k==0xa010:b=b.replace(b'G2NR_SPRINT_LAND.ASC',b'G2NR_SPRINT_CUSTOM.ASC')
  d.append(chunk(k,b))
 target.write_bytes(b''.join(d));a,test=decode(target);_,pre=decode(old/f'G2NR_SPRINT-T_{m}RUNL_2_{m}RUN.MAN');_,run=decode(old/f'G2NR_SPRINT-S_{m}RUNL.MAN');g=global_mats(test,parents);sole=np.array([[skin(v)[q,1].min() for q in foot_groups] for v in g]);
 assert a['frames']==len(seq) and a['fps']==50 and a['next']==next_ and np.max(np.abs(test[0]-normalize(run[0 if side=='L' else 16])))<.025 and np.max(np.abs(test[-1,1:]-pre[-1,1:]))<.025
 assert np.min(np.diff(test[:,0,2,3]))>=-.01;print(name,a['frames'],a['bbox'],'travel',test[-1,0,2,3], 'min boot sole',sole.min())
msb=list(chunks((old/'G2NR_SPRINT.MSB').read_bytes()));new=[]
for k,d in msb:
 if k==0xf520 and d.startswith((b'T_RUNL_2_RUN\n',b'T_MAGRUNL_2_MAGRUN\n')):
  name=d.split(b'\n')[0].decode();m='MAG' if 'MAG' in name else '';next_=f'S_{m}RUN';frames=load_man(assets/f'G2NR_SPRINT-{name}.MAN')['frames'];
  new.append((k,ln(name)+struct.pack('<I',1)+ln(next_)+struct.pack('<2f',.10,.10)+ln('M.')+ln('G2NR_SPRINT_CUSTOM.ASC')+ln('F')+struct.pack('<II3f',0,frames-1,50.,0.,1.)))
  new.append((0xf5a0,struct.pack('<I',2)))
  for frame in (12,20):new.append((0xf5a2,struct.pack('<I',frame)+ln('RUN')+struct.pack('<2f',1000.,1.)))
  new.append((0xf5af,b''))
 else:new.append((k,d))
# The original engine has separate left and right foot stop IDs. The two
# right IDs are native F540 blends, overridden here as F520 just like the
# already working short-fall override. No new names inserted into the base.
stock=list(chunks((src/'HUMANS.MSB').read_bytes()));extra=[]
for m in ('','MAG'):
 name=f'T_{m}RUNR_2_{m}RUN';next_=f'S_{m}RUN';frames=load_man(assets/f'G2NR_SPRINT-{name}.MAN')['frames'];assert any(k==0xf540 and d.startswith(ln(name)) for k,d in stock)
 extra.append((0xf520,ln(name)+struct.pack('<I',1)+ln(next_)+struct.pack('<2f',.10,.10)+ln('M.')+ln('G2NR_SPRINT_CUSTOM.ASC')+ln('F')+struct.pack('<II3f',0,frames-1,50.,0.,1.)))
 extra.append((0xf5a0,struct.pack('<I',2)))
 for frame in (12,20):extra.append((0xf5a2,struct.pack('<I',frame)+ln('RUN')+struct.pack('<2f',1000.,1.)))
 extra.append((0xf5af,b''))
assert [k for k,d in new[-3:]]==[0xf5ff,0xf2ff,0xffff]
new=new[:-3]+extra+new[-3:]
(assets/'G2NR_SPRINT.MSB').write_bytes(b''.join(chunk(k,d) for k,d in new));oldnames=[d.split(b'\n')[0] for k,d in msb if k==0xf520];newnames=[d.split(b'\n')[0] for k,d in new if k==0xf520];assert newnames==oldnames+[b'T_RUNR_2_RUN',b'T_MAGRUNR_2_MAGRUN']

for f in old.iterdir():
 if f.name not in ['G2NR_SPRINT-T_RUNL_2_RUN.MAN','G2NR_SPRINT-T_MAGRUNL_2_MAGRUN.MAN','G2NR_SPRINT.MSB']:assert (assets/f.name).read_bytes()==f.read_bytes()
print('only existing stop clip names changed; all other run resources bit-identical')
