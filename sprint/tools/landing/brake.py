"""Contact-constrained stop after the approved 5.2 m/s sprint.
Starting and ending poses match the shipped loop and game idle. Native Potion
sprint stop is used as upper-body counterbalance reference, not the old loop.
"""
from landing import *
from retarget_mocap import rot_between
from scipy.interpolate import CubicHermiteSpline
from scipy.spatial.transform import RotationSpline

fps=50.;dur=.50;times=np.arange(26)/fps

def ease(x):
 x=np.clip(x,0.,1.);return x*x*(3-2*x)
def unit(v):return v/max(np.linalg.norm(v),1e-8)
def orient(p,i,goal):
 g=global_mats(p,parents);p[i,:3,:3]=g[parents[i],:3,:3].T@goal

def interp_rot(a,b,t):return Slerp([0,1],R.from_matrix([a,b]))(float(np.clip(t,0,1))).as_matrix()
def pole(g,th,cl,ft):
 h,k,a=[g[i,:3,3] for i in [th,cl,ft]];d=unit(a-h);v=k-h-d*np.dot(k-h,d);return unit(v) if np.linalg.norm(v)>1e-6 else np.array([0.,0.,1.])

def solve(p,th,cl,ft,toe,target,rotation,kpole,ref):
 g=global_mats(p,parents);hip=g[th,:3,3];a=np.linalg.norm(p[cl,:3,3]);b=np.linalg.norm(p[ft,:3,3]);ankle=target-rotation@p[toe,:3,3];d=unit(ankle-hip);distance=min(a+b-.15,max(abs(a-b)+.2,np.linalg.norm(ankle-hip)))
 bend=kpole-d*np.dot(kpole,d)
 if np.linalg.norm(bend)<1e-6:bend=np.array([0.,0.,1.])-d*np.dot(np.array([0.,0.,1.]),d)
 k=(a*a+distance*distance-b*b)/(2*distance);h=np.sqrt(max(0,a*a-k*k));knee=hip+d*k+unit(bend)*h;an=hip+d*distance
 for bone,child,v in [(th,cl,knee-hip),(cl,ft,an-knee)]:
  rr=ref[bone,:3,:3];orient(p,bone,rot_between(rr@p[child,:3,3],v)@rr)
 orient(p,ft,rotation)

def make(mode):
 _,run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN');_,previous=decode(old/f'G2NR_SPRINT-T_{mode}RUNL_2_{mode}RUN.MAN');_,reference=decode(src/f'HUMANS_SPRINT-T_{mode}RUNL_2_{mode}RUN.MAN');
 start=normalize(run[0]);end=normalize(previous[-1]);
 # The kinetic energy is dissipated before the standing settle. The curve
 # begins at the precise approved run speed; zero speed only at the end.
 v=PchipInterpolator([0,.06,.13,.21,.30,.37,.50],[520.,410.,220.,90.,25.,0.,0.]);integ=v.antiderivative();travel=integ(times)-integ(0.);end[0,2,3]=travel[-1];
 initial=global_mats(start,parents);final=global_mats(end,parents)
 # Reach the native standing pose after a short counterbalance, as in the
 # original elixir stop. Both feet take load, without a deep squat.
 seq=np.empty((len(times),len(names),4,4));tref=np.linspace(0,1,len(reference));domain=np.clip(times/.38,0.,1.)
 native=np.tile(np.eye(4),(len(times),len(names),1,1))
 for bone in range(len(names)):
  native[:,bone,:3,:3]=Slerp(tref,R.from_matrix(reference[:,bone,:3,:3]))(domain).as_matrix();native[:,bone,:3,3]=PchipInterpolator(tref,reference[:,bone,:3,3],axis=0)(domain)
 ycurve=PchipInterpolator([0,.07,.15,.23,.33,.41,.50],[start[0,1,3],91.0,86.5,88.0,93.0,96.0,end[0,1,3]])
 gs=global_mats(start,parents);ge=global_mats(end,parents)
 def pitch_of(g):
  axis=g[6,:3,3]-g[1,:3,3];return np.degrees(np.arctan2(axis[2],axis[1]))
 # The authentic elixir transition leans back about 17 degrees on braking.
 # Preserve this clear whole-body counterbalance, not a slight upright walk.
 pitch=PchipInterpolator([0,.06,.12,.19,.26,.34,.43,.50],[pitch_of(gs),-4.,-16.,-17.,-11.,-2.,pitch_of(ge),pitch_of(ge)])
 for i,t in enumerate(times):
  w=ease(t/.43);p=mix(start,end,w);p[0,2,3]=travel[i];p[0,0,3]=0.;p[0,1,3]=float(ycurve(t))
  env=.65*np.sin(np.pi*np.clip(t/.43,0,1))**2
  # Original braking torso acts as a reference, preserve our existing
  # shoulder attachments and the magic stance on the right arm.
  for bone in [1,2,3,4,5,6,8,9,10,11,15,16,17,18]:
   if mode and 15<=bone<=18:continue
   p[bone,:3,:3]=interp_rot(p[bone,:3,:3],native[i,bone,:3,:3],env)
  # Coherent pelvis and chest inclination; avoid bending a single spine joint.
  g=global_mats(p,parents);delta=float(pitch(t)-pitch_of(g));orient(p,1,R.from_euler('x',delta*.45,degrees=True).as_matrix()@g[1,:3,:3]);g=global_mats(p,parents);delta=float(pitch(t)-pitch_of(g));orient(p,2,R.from_euler('x',delta,degrees=True).as_matrix()@g[2,:3,:3])
  seq[i]=p
 # The same joint/mesh geometry used for the previous approved V5. Anchor
 # the left heel first at its actual contact vertex, then roll on the toe.
 legs=[(26,27,28,29),(30,31,32,33)];baseg=global_mats(seq,parents).copy()
 heel_index=int(foot_groups[0][np.argmin(skin(initial)[foot_groups[0],1])]);heel=skin(initial)[heel_index].copy();heel[1]=max(0.,heel[1]);l0=initial[28,:3,:3];lflat=final[28,:3,:3];heelLocal=l0.T@(skin(initial)[heel_index]-initial[28,:3,3]);ltoeLocal=start[29,:3,3];left_anchor=heel+lflat@(ltoeLocal-heelLocal);left_anchor[1]=0.5
 r0=initial[32,:3,:3];rflat=final[32,:3,:3];right0=initial[33,:3,3].copy();rfinal=final[33,:3,3].copy();lfinal=final[29,:3,3].copy();
 print(mode or 'BASE','travel',travel[-1],'initial heel',heel,'first anchor',left_anchor,'final toes',lfinal,rfinal)
 for i,t in enumerate(times[1:-1],1):
  p=seq[i];raw=baseg[i]
  for j,(th,cl,ft,toe) in enumerate(legs):
   fixfloor=False
   if j==0:
    if t<.10:
     rot=interp_rot(l0,lflat,ease(t/.10));goal=heel+rot@(ltoeLocal-heelLocal);fixfloor=True
    elif t<=.24:
     rot=R.from_euler('x',18*ease((t-.18)/.06),degrees=True).as_matrix()@lflat;goal=left_anchor.copy();fixfloor=True
    elif t<.40:
     w=ease((t-.24)/.16);goal=(1-w)*left_anchor+w*lfinal;goal[1]+=9*np.sin(np.pi*w)**2;rot=interp_rot(R.from_euler('x',18,degrees=True).as_matrix()@lflat,lflat,w)
    else:goal=lfinal.copy();rot=lflat;fixfloor=True
   else:
    if t<.24:
     w=ease(t/.24);goal=(1-w)*right0+w*rfinal;goal[1]+=10*np.sin(np.pi*w)**2;rot=interp_rot(r0,rflat,w)
    else:goal=rfinal.copy();rot=rflat;fixfloor=True
   sag=unit(np.array([-.06 if j==0 else .06,0.,1.]));startpole=pole(initial,th,cl,ft);endpole=pole(final,th,cl,ft);a=ease(t/.10);b=ease((t-.34)/.16);kp=unit((1-b)*unit((1-a)*startpole+a*sag)+b*endpole)
   solve(p,th,cl,ft,toe,goal,rot,kp,raw)
   g=global_mats(p,parents);low=float(skin(g)[foot_groups[j],1].min());floor=.1
   # Keep swing feet above ground until the authored contact.
   if j==0 and .24<t<.40:floor+=min(2.,70*(.40-t),70*(t-.24))
   if j==1 and t<.24:floor+=min(4.,80*(.24-t))
   if fixfloor or low<floor:
    target=goal.copy();target[1]+=floor-low if fixfloor else max(0.,floor-low);solve(p,th,cl,ft,toe,target,rot,kp,raw)
  # Return to the exact standing pose as early as both boots are planted.
  if t>.40:
   w=ease((t-.40)/.10);q=end.copy();q[0,2,3]=travel[i];p[:]=mix(p,q,w)
 seq[0]=start;seq[-1]=end
 g=global_mats(seq,parents);sole=np.array([[skin(v)[q,1].min() for q in foot_groups] for v in g]);print('root velocity',np.diff(seq[:,0,2,3])*fps);print('soles',sole[::2].round(1));print('right toe after contact',np.round(g[15:,33][:,[0,2],3],1));return seq,run
if __name__=='__main__':
 for mode in ('','MAG'):
  s,r=make(mode);np.savez(root/f'brake_{mode or "BASE"}.npz',stop=s,run=r)
