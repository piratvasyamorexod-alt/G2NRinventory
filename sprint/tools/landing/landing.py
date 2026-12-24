"""Landing transition based on Gothic's actual jump and approved sprint."""
import sys,math,struct
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from rig import *
from scipy.spatial.transform import Slerp,RotationSpline
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter1d
root=Path(__file__).parent
src=root/'extracted'; old=root/'sprint-overlay-v10'; out=root/'landing-preview';out.mkdir(exist_ok=True)
names,parents,bind,bb,cb,rt,cs=load_mdh(src/'HUMANS.MDH');assert cs==0xc63488c2

def decode(path):
 a=load_man(path);assert a['cs']==cs
 loc=np.tile(bind,(a['frames'],1,1,1));d=a['local'].copy();d[:,:,:3,:3]=d[:,:,:3,:3].transpose(0,1,3,2);loc[:,a['nodes']]=d
 return a,loc

def mix(a,b,t):
 z=(1-t)*a+t*b
 for j in range(len(names)):
  z[j,:3,:3]=Slerp([0,1],R.from_matrix(np.stack([a[j,:3,:3],b[j,:3,:3]])))(t).as_matrix()
 return z

def normalize(p):
 p=p.copy();p[0,0,3]=0.;p[0,2,3]=0.;return p

def armor(f):
 d=Path(f).read_bytes();p=0;geometry=None
 while p+6<=len(d):
  typ,n=struct.unpack_from('<HI',d,p);pos=p+6
  if typ==0xb100:
   ver,size=struct.unpack_from('<HI',d,pos);st=pos+6;meta=st+size;ns=d[meta];voff,vc,*_=struct.unpack_from('<4I',d,meta+1);faces=[];mats=[]
   for i in range(ns):
    triOff,triN,wOff,wN,*_=struct.unpack_from('<20I',d,meta+17+80*i)
    wedges=np.array([struct.unpack_from('<H',d,st+wOff+24*j+20)[0] for j in range(wN)])
    tris=np.frombuffer(d[st+triOff:st+triOff+6*triN],dtype='<u2').reshape(-1,3);faces.extend(wedges[tris].tolist());mats.extend([i]*triN)
   geometry=(vc,np.array(faces),np.array(mats))
  elif typ==0xb1ff and geometry:
   vc,faces,mats=geometry;k=pos+4;weights=[]
   for i in range(vc):
    c=struct.unpack_from('<I',d,k)[0];k+=4;v=[]
    for j in range(c):
     w,x,y,z,node=struct.unpack_from('<4fB',d,k);k+=17;v.append((node,w,np.array([x,y,z])))
    weights.append(v)
   return faces,mats,weights
  p=pos+n
 raise ValueError(f)
faces,mats,weights=armor(src/'ARMOR_LEATHER_L.MDM')
vid=[];ni=[];ws=[];pos=[]
for i,w in enumerate(weights):
 for n,wt,pt in w:vid.append(i);ni.append(n);ws.append(wt);pos.append(pt)
vid=np.array(vid);ni=np.array(ni);ws=np.array(ws);pos=np.array(pos)
def skin(g):
 verts=np.zeros((len(weights),3));out=np.einsum('wij,wj->wi',g[ni,:3,:3],pos)+g[ni,:3,3];np.add.at(verts,vid,out*ws[:,None]);return verts

foot_groups=[np.array([i for i,w in enumerate(weights) if max(w,key=lambda x:x[1])[0] in nodes]) for nodes in (set(range(26,30)),set(range(30,34)))]

def landing(run,jump,land,magic=False):
 # Moving stumble: the character continues to travel even during the first
 # impact. The approved running cycle is the trajectory, not the standing
 # landing. Absorption, asymmetric balance steps and torso compensation
 # damp out over about one second without a stationary crouch.
 def orient(p,i,goal):
  g=global_mats(p,parents);p[i,:3,:3]=g[parents[i],:3,:3].T@goal
 def tilt(p,i,pitch,roll):
  g=global_mats(p,parents);orient(p,i,R.from_euler('xz',[pitch,roll],degrees=True).as_matrix()@g[i,:3,:3])
 def unit(v):return v/max(np.linalg.norm(v),1e-8)
 def aim(p,node,child,direction):
  g=global_mats(p,parents);v=unit(g[node,:3,:3]@p[child,:3,3]);w=unit(direction);cross=np.cross(v,w);dot=float(np.clip(v@w,-1,1));length=np.linalg.norm(cross)
  if length>1e-7:orient(p,node,R.from_rotvec(cross/length*np.arctan2(length,dot)).as_matrix()@g[node,:3,:3])
 def solve_leg(p,th,cl,ft,ankle,foot_rotation):
  # Stable anatomical pole: human knees hinge in the forward sagittal
  # plane. Do not infer this pole from a nearly straight previous leg;
  # that projection changes sign and can flip the knee sideways.
  g=global_mats(p,parents);hip=g[th,:3,3];a=np.linalg.norm(p[cl,:3,3]);b=np.linalg.norm(p[ft,:3,3]);direction=unit(ankle-hip);distance=min(a+b-.25,max(abs(a-b)+.25,np.linalg.norm(ankle-hip)))
  side=-1. if th==26 else 1.
  pole=unit(np.array([side*.055,0.,1.]))
  bend=pole-direction*np.dot(pole,direction)
  if np.linalg.norm(bend)<1e-6:bend=np.array([0.,-1.,0.])-direction*np.dot(np.array([0.,-1.,0.]),direction)
  kproj=(a*a+distance*distance-b*b)/(2*distance);height=np.sqrt(max(0,a*a-kproj*kproj));knee_goal=hip+direction*kproj+unit(bend)*height
  ankle_goal=hip+direction*distance
  aim(p,th,cl,knee_goal-hip);g=global_mats(p,parents);aim(p,cl,ft,ankle_goal-g[cl,:3,3]);orient(p,ft,foot_rotation)
 # The reference is a dedicated recovery sequence (rather than a run
 # cycle with an additive torso wobble). The performer in CMU 104_13
 # transfers from one clearly loaded foot to the other, and 127_26 shows
 # the short, asymmetric ground recovery following a running jump.
 duration=.94;n=int(round(duration*50));tt=np.arange(n+1)/50.;u=tt/duration
 # Keep the whole-body center travelling forward despite the lost balance.
 velocity=PchipInterpolator([0.,.10,.28,.50,.70,.94],[295.,245.,275.,350.,455.,520.])
 travel=velocity.antiderivative();z=travel(tt)-travel(0.)
 phase=np.clip(22+50*(tt-.74),0,32)
 seq=np.tile(np.eye(4),(len(tt),len(names),1,1));native_t=np.arange(33)
 for i in range(len(names)):
  seq[:,i,:3,:3]=Slerp(native_t,R.from_matrix(run[:,i,:3,:3]))(phase).as_matrix()
  seq[:,i,:3,3]=PchipInterpolator(native_t,run[:,i,:3,3],axis=0)(phase)
 a=normalize(jump[0]);a[0,1,3]+=1.0
 def ease(u):
  u=np.clip(u,0.,1.);return u*u*u*(10-15*u+6*u*u)
 for k,t in enumerate(tt):
  w=ease(t/.24);seq[k]=mix(a,seq[k],w);seq[k,0,2,3]=z[k];seq[k,0,0,3]=0
 # Root rises quickly from the landing pose. Two slight dips track the
 # weight-bearing steps; never sit in a deep crouch.
 seq[:,0,1,3]=PchipInterpolator([0.,.08,.20,.31,.43,.55,.65,.76,.94],[a[0,1,3],a[0,1,3]-2.,91.,88.,88.,92.,89.,91.,run[0,0,1,3]])(tt)
 g0=global_mats(seq[0],parents);la=g0[28,:3,3].copy();ra=g0[32,:3,3].copy();lr=g0[28,:3,:3].copy();rr=g0[32,:3,:3].copy()
 # Contact times: right catches the landing, left takes the first uneven
 # step, right catches the next. Feet remain fixed in world coordinates
 # while loaded; each swing has a continuous arc and a wider placement.
 lcontact=np.array([-28.,la[1],float(travel(.27)-travel(0.))+46.]);rcontact=np.array([25.,ra[1],float(travel(.53)-travel(0.))+42.])
 runend=run[0].copy();runend[0,2,3]=z[-1];ge=global_mats(runend,parents);lend=ge[28,:3,3];rend=ge[32,:3,3]
 def swing(f,t0,t1,p0,p1,h):
  if f<=t0:return p0.copy(),0.
  if f>=t1:return p1.copy(),1.
  v=(f-t0)/(t1-t0);w=ease(v);p=(1-w)*p0+w*p1;p[1]+=h*np.sin(np.pi*v)**2;return p,v
 raw=seq.copy()
 # The measured 104_13 torso trace (frames 105–185) progresses from a
 # rightward roll of roughly 20 degrees to the opposite 28-degree roll.
 # Scale it into a damped three-step recovery without sideways world drift.
 measured=np.array([-15.4,-15.5,-18.3,-19.7,-20.5,-12.8,-.5,20.3,28.5])
 trace=PchipInterpolator(np.linspace(.07,.46,len(measured)),measured)
 sway=PchipInterpolator([0,.09,.19,.28,.43,.53,.65,.77,.94],[0,9,20,7,-22,-9,12,4,0])(tt)
 roll=[]
 for t in tt:
  if t<.07:roll.append(float(ease(t/.07)*measured[0]))
  elif t<=.46:roll.append(float(trace(t)))
  else:roll.append(float(PchipInterpolator([.46,.60,.69,.79,.94],[28.5,8.,-13.,-5.,0.])(t)))
 pitch=PchipInterpolator([0,.08,.19,.31,.43,.57,.72,.94],[0,12,20,9,10,-4,4,0])(tt)
 arm=PchipInterpolator([0,.08,.18,.31,.43,.55,.68,.80,.94],[0,.65,1.,.85,1.,.60,.45,.15,0])(tt)
 for j,t in enumerate(tt[1:-1],1):
  p=seq[j];b=global_mats(raw[j],parents)
  if t<=.27:lf,vl=swing(t,.025,.27,la,lcontact,22.)
  elif t<=.50:lf=lcontact.copy();vl=0.
  else:lf,vl=swing(t,.50,.94,lcontact,lend,30.)
  if t<=.20:rf=ra.copy();vr=0.
  elif t<=.53:rf,vr=swing(t,.20,.53,ra,rcontact,28.)
  elif t<=.72:rf=rcontact.copy();vr=0.
  else:rf,vr=swing(t,.72,.94,rcontact,rend,20.)
  # The left/right support foot anchors transfer body mass across the feet.
  p[1,:3,3]+=b[0,:3,:3].T@np.array([sway[j],0.,0.])
  # Use native planted-foot rotation, and the original sprint foot's
  # articulation during lifting. Blend back into the approved cycle late.
  finish=ease((t-.68)/.26)
  lf=(1-finish)*lf+finish*b[28,:3,3];rf=(1-finish)*rf+finish*b[32,:3,3]
  def footrot(rest,native,phase):
   w=np.sin(np.pi*phase)**2;w=max(w,finish);return Slerp([0,1],R.from_matrix(np.stack([rest,native])))(w).as_matrix()
  solve_leg(p,26,27,28,lf,footrot(lr,b[28,:3,:3],vl));solve_leg(p,30,31,32,rf,footrot(rr,b[32,:3,:3],vr))
  tilt(p,2,pitch[j]*.55,roll[j]*.65);tilt(p,4,pitch[j]*.45,roll[j]*.35);tilt(p,6,-pitch[j]*.45,-roll[j]*.42)
  # The arms oppose the lateral fall, following the reference actor's
  # asymmetric catch. The magic arm remains extended.
  left_gain=(1.0 if roll[j]<0 else .55);right_gain=(1.0 if roll[j]>0 else .55)
  tilt(p,9,-7*arm[j],-38*arm[j]*left_gain);tilt(p,10,0,-12*arm[j]*left_gain)
  if not magic:tilt(p,16,-7*arm[j],38*arm[j]*right_gain);tilt(p,17,0,12*arm[j]*right_gain)
 # Continuous quaternion smoothing reduces abrupt changes without wiping out
 # the broad torso roll or the already approved final sprint phase.
 n=len(seq);domain=np.arange(n);weight=np.clip(domain/4,0,1)*np.clip((n-1-domain)/8,0,1)
 for i in range(1,len(names)):
  q=R.from_matrix(seq[:,i,:3,:3]).as_quat()
  for j in range(1,len(q)):
   if np.dot(q[j],q[j-1])<0:q[j]*=-1
  sigma=2.2 if i in range(2,20) else 1.0;f=gaussian_filter1d(q,sigma=sigma,axis=0,mode='nearest');f/=np.linalg.norm(f,axis=1,keepdims=True)
  for j in range(1,n-1):seq[j,i,:3,:3]=Slerp([0,1],R.from_quat(np.stack([q[j],f[j]])))(weight[j]).as_matrix()
 # After interpolation, correct only the foot whose boot intersects the
 # floor. The pelvis remains smooth; knee IK absorbs the correction.
 for j in range(1,len(seq)-1):
  p=seq[j]
  for th,cl,ft,group in [(26,27,28,foot_groups[0]),(30,31,32,foot_groups[1])]:
   for _ in range(2):
    g=global_mats(p,parents);low=float(skin(g)[group,1].min())
    if low>=-.75:break
    goal=g[ft,:3,3].copy();goal[1]+=-low+.1;solve_leg(p,th,cl,ft,goal,g[ft,:3,:3].copy())
 seq[0]=raw[0];seq[-1]=run[0];seq[-1,0,2,3]=z[-1]
 assert np.max(np.abs(seq[-1,1:]-run[0,1:]))<.01
 print('moving landing duration',duration,'root speed min/max',np.min(np.diff(seq[:,0,2,3])*50),np.max(np.diff(seq[:,0,2,3])*50),'root distance',seq[-1,0,2,3]);print('hips',np.round(global_mats(seq,parents)[:,1,1,3],1))
 return seq

def chunk(t,b):return struct.pack('<HI',t,len(b))+b
def pack(name,next_,loc,filename):
 n=len(names);q=R.from_matrix(loc[:,:,:3,:3].transpose(0,1,3,2).reshape(-1,3,3)).as_quat().reshape(len(loc),n,4);q=np.where(q[:,:,3:4]<0,-q,q);p=loc[:,:,:3,3];pmin=float(p.min());scale=float((p.max()-pmin)/65535)
 rv=np.clip(np.rint(q[:,:,:3]/(2.1/65535)+32767),0,65535).astype('<u2');pv=np.clip(np.rint((p-pmin)/scale),0,65535).astype('<u2')
 packed=struct.pack('<I',cs)+struct.pack('<%dI'%n,*range(n))+np.concatenate([rv,pv],-1).astype('<u2').tobytes()
 bbox=(-125.,-125.,-125.,125.,125.,125.);h=struct.pack('<H',12)+name.encode()+b'\n'+struct.pack('<III4f6f',1,len(loc),n,50.,50.,pmin,scale,*bbox)+next_.encode()+b'\n'
 source=bytes(16)+b'\\_WORK\\DATA\\ANIMS\\G2NR_SPRINT_LAND.ASC\n'+f'ANI ("{name}" 1 "{next_}" 0.10 0.06 M. "G2NR_SPRINT_LAND.ASC" F 0 {len(loc)-1})\n'.encode()
 filename.write_bytes(chunk(0xa000,b'')+chunk(0xa020,h)+chunk(0xa010,source)+chunk(0xa090,packed));_,test=decode(filename);assert np.max(abs(test[:,:,:3,3]-loc[:,:,:3,3]))<.01 and np.max(abs(test[:,:,:3,:3]-loc[:,:,:3,:3]))<.02
 return test

if __name__=='__main__':
 _,jump=decode(src/'HUMANS-S_JUMP.MAN');_,down=decode(src/'HUMANS-T_JUMP_2_STAND.MAN');_,flight=decode(src/'HUMANS-T_RUNL_2_JUMP.MAN')
 for mode in ['', 'MAG']:
  _,run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN');seq=landing(run,jump,down,mode=='MAG');name=f'T_JUMP_2_{mode}RUNL';test=pack(name,f'S_{mode}RUNL',seq,out/f'G2NR_SPRINT_LAND-{name}.MAN');np.savez(out/f'{mode or "BASE"}.npz',jump=flight,land=test,run=run)
