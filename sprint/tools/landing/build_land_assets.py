from landing import *
import shutil
# Separate overlays allow sprint without a landing override if a mod uses a
# different jump skeleton or specialized native transition.
from scipy.interpolate import PchipInterpolator
assetdir=root/'overlay_assets';assetdir.mkdir(exist_ok=True)
_,jump=decode(src/'HUMANS-S_JUMP.MAN');_,down=decode(src/'HUMANS-T_JUMP_2_STAND.MAN')
_,fall=decode(src/'HUMANS-S_FALLDN.MAN');_,falldown=decode(src/'HUMANS-T_FALLDN_2_STAND.MAN')
_,acro_j=decode(src/'HUMANS_ACROBATIC-T_JUMP_2_RUNL.MAN');_,acro_f=decode(src/'HUMANS_ACROBATIC-T_FALLDN_2_RUNL.MAN')
_,run=decode(old/'G2NR_SPRINT-S_RUNL.MAN');_,mag=decode(old/'G2NR_SPRINT-S_MAGRUNL.MAN')

def acro(source,cycle,preserve):
 # Preserve original acrobatic flight/roll and ground arrival. Only the
 # final release is redirected to the already approved sprint phase.
 # Native forward displacement and time remain untouched.
 ts=np.arange(len(source))/25.;tt=np.arange(2*len(source)-1)/50.;seq=np.tile(np.eye(4),(len(tt),len(names),1,1))
 for i in range(len(names)):
  seq[:,i,:3,:3]=Slerp(ts,R.from_matrix(source[:,i,:3,:3]))(tt).as_matrix()
  seq[:,i,:3,3]=PchipInterpolator(ts,source[:,i,:3,3],axis=0)(tt)
 seq[:,0,2,3]-=seq[0,0,2,3]
 seq[:,0,0,3]-=seq[0,0,0,3]
 orig=seq.copy();k=preserve*2
 for j in range(k+1,len(seq)):
  u=(j-k)/(len(seq)-1-k);w=u*u*(3-2*u)
  # Blend to running phase at the first keyframe; preserve native root speed.
  target=cycle[0].copy();target[0,2,3]=orig[j,0,2,3];target[0,0,3]=orig[j,0,0,3]*(1-w)
  seq[j]=mix(orig[j],target,w);seq[j,0,2,3]=orig[j,0,2,3]
 # Retain exact native displacement through acrobatic contact, then ramp
 # the outgoing roll's root speed into the verified forward sprint pace.
 v0=max(0.,(orig[k,0,2,3]-orig[k-1,0,2,3])*50.);T=(len(seq)-1-k)/50.
 for j in range(k+1,len(seq)):
  u=(j-k)/(len(seq)-1-k);seq[j,0,2,3]=orig[k,0,2,3]+T*(v0*u+(520.-v0)*(u**3-.5*u**4))
 seq[-1,0,0,3]=0.;assert np.max(abs(seq[-1,1:]-cycle[0,1:]))<.01
 return seq

def msb(name,animations,blend=.1):
 orig=list(chunks((old/'G2NR_SPRINT.MSB').read_bytes()));buf=b''
 for key,data in orig[:5]:
  if key==0xf100:data=data.replace(b'G2NR_SPRINT.MDS',name.encode()+b'.MDS')
  buf+=chunk(key,data)
 for an,next_,seq in animations:
  def ln(s):return s.encode('ascii')+b'\n'
  buf+=chunk(0xf520,ln(an)+struct.pack('<I',1)+ln(next_)+struct.pack('<2f',blend,.06)+ln('M.')+ln('G2NR_SPRINT_LAND.ASC')+ln('F')+struct.pack('<II3f',0,len(seq)-1,50.,0.,1.))
  # Use native RUN ground-contact sound event, as in the game's stationary
  # landing. Acro's native transition has no event and is left silent.
  if name=='G2NR_SPRINT_LAND':
   buf+=chunk(0xf5a0,struct.pack('<I',1))+chunk(0xf5a2,struct.pack('<I',1)+ln('RUN')+struct.pack('<2f',1000.,1.))+chunk(0xf5af,b'')
  pack(an,next_,seq,assetdir/f'{name}-{an}.MAN')
 buf+=b''.join(chunk(k,b) for k,b in orig[-3:]);(assetdir/f'{name}.MSB').write_bytes(buf)
 shutil.copyfile(old/'G2NR_SPRINT.MDH',assetdir/f'{name}.MDH')
 print(name, [(a,b,len(c)) for a,b,c in animations])
for normal in [True,False]:
 if normal:
  name='G2NR_SPRINT_LAND';animations=[('T_JUMP_2_RUNL','S_RUNL',landing(run,jump,down)),('T_JUMP_2_MAGRUNL','S_MAGRUNL',landing(mag,jump,down,True)),('T_FALLDN_2_RUNL','S_RUNL',landing(run,fall,falldown))]
 else:
  name='G2NR_SPRINT_ALAND';animations=[('T_JUMP_2_RUNL','S_RUNL',acro(acro_j,run,10)),('T_JUMP_2_MAGRUNL','S_MAGRUNL',acro(acro_j,mag,10)),('T_FALLDN_2_RUNL','S_RUNL',acro(acro_f,run,18))]
 msb(name,animations,blend=.10 if normal else 0.)
