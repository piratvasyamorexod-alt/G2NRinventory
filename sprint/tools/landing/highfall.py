"""Short, non-damaging S_FALLDN contact into the existing accepted sprint.
Pose motion is derived from the exact game fall hold and our 0.3.5 clip.
The high-impact FALLEN/FALLENB/stand transitions are not rewritten.
"""
from landing import *
from retarget_mocap import rot_between
from scipy.interpolate import CubicHermiteSpline
from scipy.spatial.transform import RotationSpline

fps=50.; duration=.96

def ease(x):
 x=np.clip(x,0.,1.);return x*x*(3-2*x)
def unit(v):return v/max(np.linalg.norm(v),1e-8)
def orient(p,i,goal):
 g=global_mats(p,parents);p[i,:3,:3]=g[parents[i],:3,:3].T@goal

def basis(d,s):
 d=unit(d);s=s-d*np.dot(d,s)
 if np.linalg.norm(s)<1e-6:s=np.cross(d,[1,0,0] if abs(d[0])<.9 else [0,1,0])
 s=unit(s);return np.c_[d,s,unit(np.cross(d,s))]

def pole_at(g,th,cl,ft):
 h,k,a=[g[i,:3,3] for i in [th,cl,ft]];d=unit(a-h);b=k-h-d*np.dot(k-h,d);return unit(b) if np.linalg.norm(b)>1e-6 else np.array([0.,0.,1.])

def solve_leg(p,th,cl,ft,toe,target,rotation,pole,reference):
 g=global_mats(p,parents);hip=g[th,:3,3];a=np.linalg.norm(p[cl,:3,3]);b=np.linalg.norm(p[ft,:3,3]);ankle=target-rotation@p[toe,:3,3];direction=unit(ankle-hip);distance=min(a+b-.25,max(abs(a-b)+.25,np.linalg.norm(ankle-hip)))
 bend=pole-direction*np.dot(pole,direction)
 if np.linalg.norm(bend)<1e-6:bend=np.array([0.,0.,1.])-direction*np.dot(np.array([0.,0.,1.]),direction)
 kproj=(a*a+distance*distance-b*b)/(2*distance);height=np.sqrt(max(0,a*a-kproj*kproj));knee=hip+direction*kproj+unit(bend)*height;goal=hip+direction*distance
 normal=unit(np.cross(knee-hip,goal-knee))
 for bone,child,v in [(th,cl,knee-hip),(cl,ft,goal-knee)]:
  ref=reference[bone,:3,:3];desired=rot_between(ref@p[child,:3,3],v)@ref
  # Retain anatomical knee hinge twist from the native fall pose.
  constrained=basis(v,normal)@localframes[bone].T
  desired=Slerp([0,1],R.from_matrix([constrained,desired]))(.55).as_matrix()
  orient(p,bone,desired)
 orient(p,ft,rotation)

def make(mode):
 _,native=decode(src/'HUMANS-S_FALLDN.MAN');incoming=normalize(native[0]);_,short=decode(root/'mocap_assets'/f'G2NR_SPRINT_LAND-T_JUMP_2_{mode}RUNL.MAN');_,run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN');
 time=np.arange(49)/fps;oldtime=np.arange(len(short))/fps
 # Maintain the approved exit speed and phase. Extra time is concentrated
 # in load absorption and the following catching step, not a held pose.
 curve=CubicHermiteSpline([0,.12,.32,.52,.76,.96],[0,.09,.24,.42,.60,.80],[.85,.70,.85,.85,.82,1.]);phase=np.clip(curve(time),0.,oldtime[-1]);phase[-3:]=oldtime[-3:]
 seq=np.empty((len(time),len(names),4,4));seq[:]=np.eye(4)
 for i in range(len(names)):
  seq[:,i,:3,:3]=Slerp(oldtime,R.from_matrix(short[:,i,:3,:3]))(phase).as_matrix();seq[:,i,:3,3]=PchipInterpolator(oldtime,short[:,i,:3,3],axis=0)(phase)
 baseline=seq.copy();baseg=global_mats(baseline,parents);g0=global_mats(incoming,parents)
 # Position the feet before continuous shock compression. Starting pose
 # exactly matches the actual S_FALLDN hold, not S_JUMP.
 native_y=incoming[0,1,3];target_y=PchipInterpolator([0,.04,.08,.14,.20,.30,.40],[native_y,95.5,88.0,83.0,85.0,88.5,baseline[20,0,1,3]])
 for i,t in enumerate(time):
  if i==0:seq[i]=incoming;continue
  w=ease(t/.30);p=mix(incoming,baseline[i],w); p[0,0,3]=baseline[i,0,0,3]*w*(.35+.65*ease((t-.52)/.36));p[0,2,3]=baseline[i,0,2,3];p[0,1,3]=float(target_y(t)) if t<=.40 else baseline[i,0,1,3]
  # Coherent forward pressure and counter-rotation during the landing;
  # no extreme lumbar flexion. Let extended magic hand take its usual pose.
  if t<.34:
   gain=math.sin(math.pi*t/.34)**2
   for bone,factor in [(1,.18),(2,.40),(4,.32),(6,-.26)]:
    g=global_mats(p,parents);orient(p,bone,R.from_euler('x',10*factor*gain,degrees=True).as_matrix()@g[bone,:3,:3])
  seq[i]=p
 initial=global_mats(seq[0],parents);land_pose=global_mats(seq[7],parents)
 global localframes
 localframes={}
 for th,cl,ft in [(26,27,28),(30,31,32)]:
  normal=unit(np.cross(initial[cl,:3,3]-initial[th,:3,3],initial[ft,:3,3]-initial[cl,:3,3]))
  for bone,child in [(th,cl),(cl,ft)]:localframes[bone]=basis(seq[0,child,:3,3],initial[bone,:3,:3].T@normal)
 # First two feet reach the ground separately; the left stays supported
 # while the right begins the long catching step. Use world anchors, not
 # stationary foot positions in character space.
 left0=initial[29,:3,3].copy();right0=initial[33,:3,3].copy();L=left0.copy();L[2]+=9.;L[1]=0.;RR=right0.copy();RR[2]=105.;RR[1]=0.
 print('initial toes',left0,right0,'anchors',L,RR)
 rawg=global_mats(seq,parents).copy()
 for i,t in enumerate(time[1:-1],1):
  p=seq[i];raw=rawg[i]
  for j,(th,cl,ft,toe) in enumerate([(26,27,28,29),(30,31,32,33)]):
   rg=raw[ft,:3,:3].copy();start=initial[ft,:3,:3].copy();first=left0 if j==0 else right0;anchor=L if j==0 else RR
   if j==0:
    contact=.06;release=.27;finish=.47
    if t<=contact:
     w=ease(t/contact);goal=(1-w)*first+w*anchor;plant=w;rot=Slerp([0,1],R.from_matrix([start,rg]))(w).as_matrix()
    elif t<=release:
     goal=anchor.copy();plant=1.;rot=rg
    elif t<finish:
     w=ease((t-release)/(finish-release));goal=(1-w)*anchor+w*raw[toe,:3,3];goal[1]+=5.*math.sin(math.pi*w)**2;plant=1-w;rot=rg
    else:continue
   else:
    # The right leg does not abruptly land in a symmetrical crouch.
    # It travels directly into a forward catching step, then supports
    # the body before recovering to the approved sprint phase.
    contact=.32;release=.76;finish=.90
    if t<=contact:
     w=ease(t/contact);goal=(1-w)*first+w*anchor;goal[1]+=8.*math.sin(math.pi*w)**2;plant=w**4
     rot=Slerp([0,1],R.from_matrix([start,baseg[30,ft,:3,:3]]))(w).as_matrix()
    elif t<=release:
     goal=anchor.copy();plant=1.;rot=R.from_euler('x',44*ease((t-.51)/(release-.51)),degrees=True).as_matrix()@baseg[30,ft,:3,:3]
    elif t<finish:
     w=ease((t-release)/(finish-release));goal=(1-w)*anchor+w*raw[toe,:3,3];goal[1]=max(goal[1]+8.*math.sin(math.pi*w)**2, 2.5+13.*math.sin(math.pi*w));plant=0.;rot=Slerp([0,1],R.from_matrix([R.from_euler('x',44.,degrees=True).as_matrix()@baseg[30,ft,:3,:3],rg]))(w).as_matrix()
    else:continue
   oldpole=pole_at(initial,th,cl,ft);newpole=unit(np.array([-.07 if j==0 else .07,0.,1.]));pole=unit((1-ease(t/.10))*oldpole+ease(t/.10)*newpole)
   solve_leg(p,th,cl,ft,toe,goal,rot,pole,raw)
   # The mesh sole defines the contact plane, not the abstract toe bone.
   g=global_mats(p,parents);low=float(skin(g)[foot_groups[j],1].min())
   floor=.15+min(4.,75.*(contact-t)) if j==1 and t<contact else .15
   force=plant>.99 and t>=contact
   if low<floor or force:
    target=goal.copy();target[1]+=floor-low if force else max(0.,floor-low)
    solve_leg(p,th,cl,ft,toe,target,rot,pole,raw)
  # Later poses already have the approved contact-constrained geometry.
  # Fix small transient sole penetration after interpolation, preserving root.
  for j,(th,cl,ft,toe) in enumerate([(26,27,28,29),(30,31,32,33)]):
   g=global_mats(p,parents);low=float(skin(g)[foot_groups[j],1].min())
   if low<-.65:
    goal=g[toe,:3,3].copy();goal[1]+=.1-low;solve_leg(p,th,cl,ft,toe,goal,g[ft,:3,:3].copy(),pole_at(g,th,cl,ft),g)
 # A small anatomical weight transfer is enough. Correct the large
 # inherited sideways lean of the previous jump clip instead of adding sway.
 for i,t in enumerate(time[1:-1],1):
  p=seq[i];g=global_mats(p,parents);axis=g[6,:3,3]-g[1,:3,3];roll=math.atan2(axis[0],max(1.,axis[1]));weight=.85*ease(t/.10)*(1-ease((t-.52)/.38))
  orient(p,2,R.from_euler('z',roll*weight).as_matrix()@g[2,:3,:3])
 seq[0]=incoming;seq[-1]=baseline[-1];g=global_mats(seq,parents)
 print('root y',np.round(seq[::3,0,1,3],1));print('root velocity',np.round(np.diff(seq[:,0,2,3])*fps,1));print('soles',np.round([[skin(v)[q,1].min() for q in foot_groups] for v in g[::3]],1));print('left contact drift',np.max(np.linalg.norm(g[3:16,29][:,[0,2],3]-g[3,29,[0,2],3],axis=1)))
 assert np.all(np.diff(seq[:,0,2,3])>0)
 assert np.max(abs(seq[-1,1:]-run[0,1:]))<.02
 return seq,run

if __name__=='__main__':
 for mode in ['', 'MAG']:
  seq,run=make(mode);np.savez(root/f'highfall_{mode or "BASE"}.npz',land=seq,run=run)
