"""Transfer actual free CMU captured landing motion to Gothic's 34-node rig."""
from landing import *
from bvh_run import parse_bvh

def rot_between(a,b):
 a=a/max(np.linalg.norm(a),1e-10);b=b/max(np.linalg.norm(b),1e-10);v=np.cross(a,b);s=np.linalg.norm(v);d=float(np.clip(a@b,-1,1))
 if s<1e-10:
  if d>=0:return np.eye(3)
  axis=np.cross(a,[1,0,0] if abs(a[0])<.9 else [0,1,0]);axis/=np.linalg.norm(axis);return R.from_rotvec(axis*np.pi).as_matrix()
 return R.from_rotvec(v/s*np.arctan2(s,d)).as_matrix()

def retarget(path,start,end,magicrun=None):
 sn,sp,sl,dt=parse_bvh(path);sg=global_mats(sl,sp);gb=global_mats(bind,parents);lookup={k:i for i,k in enumerate(sn)}
 f=sg[end,0,:3,3]-sg[start,0,:3,3];f[1]=0;f/=np.linalg.norm(f)
 H=np.array([[f[2],0,-f[0]],[0,1,0],[f[0],0,f[2]]]);F=np.diag([-1.,1.,1.]);C=F@H
 scale=(np.linalg.norm(bind[27,:3,3])+np.linalg.norm(bind[28,:3,3]))/(np.linalg.norm(sl[0,lookup['LeftLeg'],:3,3])+np.linalg.norm(sl[0,lookup['LeftFoot'],:3,3]))
 # Preserve measured limb directions and twists. Neutral-source calibration
 # rotates the actual motion into the Gothic bind axes (not Euler channels).
 st=sg[start:end+1];P=st[:,:,:3,3]@C.T*scale;G=C@st[:,:,:3,:3]@F;rest=F@sg[0,:,:3,:3]@F
 mp={1:'Hips',2:'LowerBack',3:'Spine',4:'Spine1',5:'Neck1',6:'Head',8:'LeftShoulder',9:'LeftArm',10:'LeftForeArm',11:'LeftHand',15:'RightShoulder',16:'RightArm',17:'RightForeArm',18:'RightHand',26:'LeftUpLeg',27:'LeftLeg',28:'LeftFoot',29:'LeftToeBase',30:'RightUpLeg',31:'RightLeg',32:'RightFoot',33:'RightToeBase'}
 direct={2:(3,'Spine'),3:(4,'Spine1'),4:(5,'Neck1'),5:(6,'Head'),8:(9,'LeftArm'),9:(10,'LeftForeArm'),10:(11,'LeftHand'),11:(12,'LeftHandIndex1'),15:(16,'RightArm'),16:(17,'RightForeArm'),17:(18,'RightHand'),18:(19,'RightHandIndex1'),26:(27,'LeftLeg'),27:(28,'LeftFoot'),28:(29,'LeftToeBase'),30:(31,'RightLeg'),31:(32,'RightFoot'),32:(33,'RightToeBase')}
 allpts=sg[:,:,:3,3]@C.T*scale;feet=[lookup[k] for k in ('LeftToeBase','LeftToeBase_end','RightToeBase','RightToeBase_end')];ground=np.percentile(allpts[:,feet,1].min(1),5);clear=np.maximum(0,P[:,feet,1].min(1)-ground)
 poses=[]
 for frame in range(len(P)):
  p=bind.copy();p[0,:3,3]=[P[frame,0,0]-P[0,0,0],P[frame,0,1]-ground,P[frame,0,2]-P[0,0,2]]
  # Treat the trunk as a continuous anatomical column. A direct, separate
  # mapping of CMU's spine joints into Gothic's very unequal spine segment
  # lengths would produce a broken-back look and excessive lumbar arch.
  up=P[frame,lookup['Neck1']]-P[frame,lookup['Hips']]
  hipr=P[frame,lookup['RightUpLeg']]-P[frame,lookup['LeftUpLeg']]
  chest_r=P[frame,lookup['RightArm']]-P[frame,lookup['LeftArm']]
  pitch=float(np.clip(np.degrees(np.arctan2(up[2],up[1])),-6.,24.))
  roll=float(np.clip(np.degrees(np.arctan2(-up[0],up[1])),-16.,16.))
  hy=float(np.clip(np.degrees(np.arctan2(-hipr[2],hipr[0])),-20.,20.))
  cy=float(np.clip(np.degrees(np.arctan2(-chest_r[2],chest_r[0])),-22.,22.))
  # Neutral hips with only natural slight pitch, not an exaggerated arch.
  pelvis_pitch=np.clip(pitch*.25,-3.,7.);pelvis_roll=roll*.38
  def torso_rot(pitch,roll,yaw):return R.from_euler('y',yaw,degrees=True).as_matrix()@R.from_euler('z',roll,degrees=True).as_matrix()@R.from_euler('x',pitch,degrees=True).as_matrix()
  pelvis=torso_rot(pelvis_pitch,pelvis_roll,hy);chest=torso_rot(pitch,roll,cy)
  for i,key in mp.items():
   if magicrun is not None and 15<=i<=18: p[i]=magicrun[0,i];continue
   if i in (8,15):continue # clavicles retain their actual Gothic attachment
   if i==1:goal=pelvis@gb[i,:3,:3]
   elif i in (2,3,4,5):
    w={2:.30,3:.57,4:.83,5:1.0}[i];goal=Slerp([0,1],R.from_matrix(np.stack([pelvis,chest])))(w).as_matrix()@gb[i,:3,:3]
   elif i==6:goal=torso_rot(pitch*.50,roll*.45,cy)@gb[i,:3,:3] # steady gaze
   else:
    k=lookup[key];goal=G[frame,k]@rest[k].T@gb[i,:3,:3]
    if i in direct:
     j,child=direct[i];v=P[frame,lookup[child]]-P[frame,k]
     if np.linalg.norm(v)>1e-6:goal=rot_between(goal@p[j,:3,3],v)@goal
   g=global_mats(p,parents);p[i,:3,:3]=g[parents[i],:3,:3].T@goal
  low=float(skin(global_mats(p,parents))[:,1].min());p[0,1,3]+=clear[frame]-low
  poses.append(p)
 poses=np.array(poses)
 # Keep the measured capture but use fixed-size animation timesteps; vertical
 # trajectory is softly regularized by measured ground contacts.
 t=np.arange(len(poses))*dt;frames=int(round(t[-1]*50))+1;u=np.linspace(0,t[-1],frames);res=np.tile(np.eye(4),(frames,len(names),1,1))
 for j in range(len(names)):
  res[:,j,:3,:3]=Slerp(t,R.from_matrix(poses[:,j,:3,:3]))(u).as_matrix();res[:,j,:3,3]=PchipInterpolator(t,poses[:,j,:3,3],axis=0)(u)
 # No change to measured direction of locomotion (small lateral movement is real).
 print(path.name,start,end,'scale',scale,'duration',round((frames-1)/50,2),'travel',res[-1,0,2,3], 'lateral',np.round([res[:,0,0,3].min(),res[:,0,0,3].max()],1))
 return res

def transition(run,jump,selected='127_26',magic=False,runtime=False):
 if selected=='127_26':clip=retarget(root/'mocap/127_26.bvh',139,232,run if magic else None)
 elif selected in ('127_25','balanced'):clip=retarget(root/'mocap/127_25.bvh',136,223,run if magic else None)
 else:clip=retarget(root/'mocap/104_13.bvh',280,378,run if magic else None)
 if selected=='balanced':
  # Retarget a genuine running jump, then blend only the recorded balancing
  # upper-body reaction. The leg contact and foot motion remain the recorded
  # running jump; no invented knee directions or manually thrown feet.
  wobble=retarget(root/'mocap/104_13.bvh',105,185,run if magic else None)
  for i in range(len(clip)):
   t=i/(len(clip)-1);w=.42*np.sin(np.pi*t)**2;k=min(len(wobble)-1,int(round(t*(len(wobble)-1))));blend=mix(clip[i],wobble[k],w)
   for node in [2,3,4,5,6,8,9,10,11,15,16,17,18]:
    if magic and 15<=node<=18:continue
    clip[i,node,:3,:3]=blend[node,:3,:3]
 # Motion-match the end of the actual native running jump rather than
 # abruptly starting the standing-jump hold pose (which differs by up to
 # 20 cm per joint). Preserve position and rotational velocity across the
 # contact. Native low-fall uses its own one-frame incoming pose.
 _,flight=decode(src/'HUMANS-T_RUNL_2_JUMP.MAN')
 is_fall=np.max(np.abs(jump[0]-decode(src/'HUMANS-S_FALLDN.MAN')[1][0]))<.01
 incoming=np.repeat(jump[:1],3,axis=0) if is_fall or runtime else flight[-3:].copy()
 incoming[:,0,2,3]-=incoming[-1,0,2,3];incoming[:,0,0,3]-=incoming[-1,0,0,3]
 if runtime or is_fall:
  # The one-frame hold is visually stationary but the hero is still
  # travelling in world space. Keep the native jump's outgoing velocity.
  speed=float((flight[-1,0,2,3]-flight[-2,0,2,3])*25.);incoming[:,0,2,3]=np.array([-.08,-.04,0.])*speed
 seq=clip.copy();nbridge=min(11,len(seq)-4)
 # Three preceding native 25 fps keys establish the incoming motion, then
 # several actual capture keys after the contact set the outgoing velocity.
 tkeys=np.r_[-.08,-.04,0.,np.arange(nbridge,nbridge+4)*.02]
 keys=np.concatenate([incoming,clip[nbridge:nbridge+4]],axis=0);u=np.arange(nbridge+1)*.02
 for j in range(len(names)):
  seq[:nbridge+1,j,:3,:3]=RotationSpline(tkeys,R.from_matrix(keys[:,j,:3,:3]))(u).as_matrix()
  seq[:nbridge+1,j,:3,3]=PchipInterpolator(tkeys,keys[:,j,:3,3],axis=0)(u)
 # Exact seam for the native jump -- no contact-frame pop.
 seq[0]=incoming[-1]
 print('incoming pose exact',np.max(abs(seq[0]-incoming[-1])))
 # Blend the last captured strides into the existing sprint. Match pose and
 # velocity; don't overlay a made-up swing on the middle of the recording.
 L=len(seq);tail_frames=16;old_end=seq[-1].copy();lastspeed=max(60.,min(520.,(seq[-1,0,2,3]-seq[-2,0,2,3])*50.));duration=tail_frames/50.
 n=tail_frames+1;end_pose=run[0];native=np.linspace(16,32,n);run_seq=np.tile(np.eye(4),(n,len(names),1,1))
 for j in range(len(names)):
  run_seq[:,j,:3,:3]=Slerp(np.arange(33),R.from_matrix(run[:,j,:3,:3]))(native).as_matrix();run_seq[:,j,:3,3]=PchipInterpolator(np.arange(33),run[:,j,:3,3],axis=0)(native)
 tail=[]
 for i in range(1,n):
  t=i/tail_frames;w=t*t*(3-2*t);p=mix(old_end,run_seq[i],w);p[0,2,3]=old_end[0,2,3]+duration*(lastspeed*t+(520-lastspeed)*(t**3-.5*t**4));p[0,0,3]=old_end[0,0,3]*(1-w);tail.append(p)
 seq=np.concatenate([seq,np.array(tail)]);seq[-1,1:]=run[0,1:];seq[-1,0,:3,:3]=run[0,0,:3,:3];seq[-1,0,1,3]=run[0,0,1,3]
 # Preserve a neutral pelvis and anatomically reasonable spinal joint
 # rotations during the crossfade as well. The full body may lean, but no
 # individual vertebral region can bend into an accordion.
 for i in range(1,len(seq)-1):
  for bone,limit in [(2,9.),(3,10.),(4,11.),(5,9.),(6,15.)]:
   delta=R.from_matrix(bind[bone,:3,:3].T@seq[i,bone,:3,:3]);d=delta.as_rotvec();mag=np.linalg.norm(d);cap=np.deg2rad(limit)
   if mag>cap:
    w=np.clip(i/9.,0.,1.);w=w*w*(3-2*w);factor=(1-w)+w*cap/mag
    seq[i,bone,:3,:3]=bind[bone,:3,:3]@R.from_rotvec(d*factor).as_matrix()
 # Keep the boot soles at or above the native plane during the crossfade.
 for i in range(1,len(seq)-1):
  low=skin(global_mats(seq[i],parents))[:,1].min()
  if low<-.5:seq[i,0,1,3]+=-low
 return seq

if __name__=='__main__':
 _,jump=decode(src/'HUMANS-S_JUMP.MAN');_,flight=decode(src/'HUMANS-T_RUNL_2_JUMP.MAN')
 for selected in ['127_25','balanced']:
  for mode in ['', 'MAG']:
   _,run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN');seq=transition(run,jump,selected,mode=='MAG');np.savez(out/f'MOCAP_{selected}_{mode or "BASE"}.npz',jump=flight,land=seq,run=run)
