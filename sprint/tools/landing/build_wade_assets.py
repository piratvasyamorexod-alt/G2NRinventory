"""Approved V5, scoped to native forward waterwalk and its two normal transitions."""
from landing import *
from fix_landing_runtime import fix_man
import shutil
overlay='G2NR_SPRINT_WADE'
out=root/'wade_assets';out.mkdir(exist_ok=True)
loop=np.load(root/'wade_preview_v5.npz')['seq']
assert len(loop)==34 and np.allclose(loop[-1,1:],loop[0,1:]) and abs(loop[-1,0,2,3]-158.4)<.001
def resample(p,n):
 t=np.linspace(0,1,len(p));v=np.linspace(0,1,n);s=np.tile(np.eye(4),(n,len(names),1,1))
 for j in range(len(names)):
  s[:,j,:3,:3]=Slerp(t,R.from_matrix(p[:,j,:3,:3]))(v).as_matrix()
  s[:,j,:3,3]=PchipInterpolator(t,p[:,j,:3,3],axis=0)(v)
 return s
def ease(t):t=np.clip(t,0,1);return t*t*(3-2*t)
def graft(name,entry):
 a,orig=decode(src/f'HUMANS-{name}.MAN');duration=(len(orig)-1)/a['fps'];n=round(duration*50)+1
 p=resample(orig,n);trans=p[:,0,:3,3].copy();trans[:,0]-=trans[0,0];trans[:,2]-=trans[0,2]
 new=normalize(loop[0]);guide=p.copy()
 for i,phase in enumerate(np.linspace(0,1,n)):
  w=ease((phase-.32)/.68) if entry else ease(1-phase/.68)
  p[i]=mix(guide[i],new,w);p[i,0,0,3]=trans[i,0];p[i,0,2,3]=trans[i,2]
 # preserve exact native outer endpoints and V5 inner endpoints (root motion
 # horizontal origin is normalized to the engine's animation-local origin).
 if entry:
  p[0]=normalize(orig[0]);p[-1]=new;p[-1,0,0,3]=trans[-1,0];p[-1,0,2,3]=trans[-1,2]
 else:
  p[0]=new;p[-1]=normalize(orig[-1]);p[-1,0,0,3]=trans[-1,0];p[-1,0,2,3]=trans[-1,2]
 # Avoid geometry extending below the waterbed on grafted crossfade frames.
 # Correct only interior root Y, do not modify matching endpoints.
 for i in range(1,len(p)-1):
  low=min(skin(global_mats(p[i],parents))[q,1].min() for q in foot_groups)
  if low<-.25:p[i,0,1,3]+=-low+.25
 return p
clips={'S_WALKWL':(loop,'S_WALKWL'), 'T_WALK_2_WALKWL':(graft('T_WALK_2_WALKWL',True),'S_WALKWL'), 'T_WALKWL_2_WALK':(graft('T_WALKWL_2_WALK',False),'S_WALK')}
ln=lambda s:s.encode('ascii')+b'\n'
for name,(p,nxt) in clips.items():
 tmp=out/f'{name}-tmp.MAN';dest=out/f'{overlay}-{name}.MAN'
 pack(name,nxt,p,tmp);fix_man(tmp,dest,blend_in=.12,blend_out=.12);tmp.unlink()
 data=[]
 for k,d in chunks(dest.read_bytes()):
  if k==0xa010:d=d.replace(b'G2NR_SPRINT_LAND.ASC',overlay.encode()+b'.ASC')
  data.append(chunk(k,d))
 dest.write_bytes(b''.join(data))
 a,test=decode(dest);assert a['frames']==len(p) and a['fps']==50 and a['next']==nxt
 print(name,len(p),'fps',a['fps'],'bbox',a['bbox'],'travel',round(test[-1,0,2,3]-test[0,0,2,3],3),'sole',round(min(skin(v)[q,1].min() for v in global_mats(test,parents) for q in foot_groups),3))
base=list(chunks((root/'mocap_assets'/'G2NR_SPRINT_LAND.MSB').read_bytes()))
stock=list(chunks((src/'HUMANS.MSB').read_bytes()))
head=[]
for k,d in base[:5]:
 if k==0xf100:d=d.replace(b'G2NR_SPRINT_LAND.MDS',overlay.encode()+b'.MDS')
 head.append((k,d))
for name,(p,nxt) in clips.items():
 assert any(k==0xf520 and d.startswith(ln(name)) for k,d in stock)
 head.append((0xf520,ln(name)+struct.pack('<I',1)+ln(nxt)+struct.pack('<2f',.12,.12)+ln('M.')+ln(overlay+'.ASC')+ln('F')+struct.pack('<II3f',0,len(p)-1,50.,0.,1.)))
 if name=='S_WALKWL':
  head.append((0xf5a0,struct.pack('<I',1)))
  native=next(d for k,d in stock if k==0xf5a1 and b'WALK_WATER\n' in d)
  head.append((0xf5a1,struct.pack('<I',1)+native[4:]))
  head.append((0xf5af,b''))
head+=base[-3:]
msb=b''.join(chunk(k,d) for k,d in head);(out/f'{overlay}.MSB').write_bytes(msb)
shutil.copyfile(root/'mocap_assets'/'G2NR_SPRINT_LAND.MDH',out/f'{overlay}.MDH')
assert [d.split(b'\n')[0] for k,d in chunks(msb) if k in (0xf520,0xf530,0xf540)]==[k.encode() for k in clips]
_,lo=decode(out/f'{overlay}-S_WALKWL.MAN');_,ent=decode(out/f'{overlay}-T_WALK_2_WALKWL.MAN');_,ext=decode(out/f'{overlay}-T_WALKWL_2_WALK.MAN')
for a,b in [(ent[-1],lo[0]),(ext[0],lo[0])]:
 assert np.max(np.abs(a[1:,:3,3]-b[1:,:3,3]))<.01 and np.max(np.abs(a[1:,:3,:3]-b[1:,:3,:3]))<.025
print('Three pre-existing IDs; all transition endpoints match V5. No backward or swim changes.')
