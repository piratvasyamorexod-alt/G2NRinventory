"""Contact-constrained capture with two genuine load-bearing steps."""
from retarget_mocap import *
from scipy.interpolate import CubicHermiteSpline

def fix_contact(seq,run):
 raw=seq.copy();n=len(seq);t=np.arange(n)/50.;g0=global_mats(raw[0],parents);rawg=global_mats(raw,parents)
 def unit(v):return v/max(np.linalg.norm(v),1e-8)
 def ease(x):
  x=np.clip(x,0.,1.);return x*x*(3-2*x)
 def orient(p,i,goal):
  g=global_mats(p,parents);p[i,:3,:3]=g[parents[i],:3,:3].T@goal
 def pole_at(g,th,cl,ft):
  h,k,a=[g[i,:3,3] for i in [th,cl,ft]];d=unit(a-h);b=k-h-d*np.dot(k-h,d);return unit(b) if np.linalg.norm(b)>1e-6 else np.array([0.,0.,1.])
 # A knee-plane frame maps both long axis and secondary twist reference.
 # It starts with the native joint's exact twist so the switch to IK does
 # not cause a sideways kick. The body then follows actual stance motion.
 def basis(d,s):
  d=unit(d);s=s-d*np.dot(d,s)
  if np.linalg.norm(s)<1e-6:s=np.cross(d,[1,0,0] if abs(d[0])<.9 else [0,1,0])
  s=unit(s);return np.c_[d,s,unit(np.cross(d,s))]
 legs=[(26,27,28,29),(30,31,32,33)];initial_poles={};localframes={}
 for th,cl,ft,toe in legs:
  initial_poles[th]=pole_at(g0,th,cl,ft);normal=unit(np.cross(g0[cl,:3,3]-g0[th,:3,3],g0[ft,:3,3]-g0[cl,:3,3]));
  if np.linalg.norm(normal)<1e-6:normal=np.array([1.,0.,0.])
  for bone,child in [(th,cl),(cl,ft)]:
   localframes[bone]=basis(raw[0,child,:3,3],g0[bone,:3,:3].T@normal)
 def solve(p,th,cl,ft,target,foot_rotation,pole,twistweight,rawpose):
  g=global_mats(p,parents);hip=g[th,:3,3];a=np.linalg.norm(p[cl,:3,3]);b=np.linalg.norm(p[ft,:3,3]);direction=unit(target-hip);distance=min(a+b-.25,max(abs(a-b)+.25,np.linalg.norm(target-hip)))
  bend=pole-direction*np.dot(pole,direction)
  if np.linalg.norm(bend)<1e-6:bend=np.array([0.,-1.,0.])-direction*np.dot(np.array([0.,-1.,0.]),direction)
  kproj=(a*a+distance*distance-b*b)/(2*distance);height=np.sqrt(max(0,a*a-kproj*kproj));knee_goal=hip+direction*kproj+unit(bend)*height;ankle_goal=hip+direction*distance
  d1=unit(knee_goal-hip);d2=unit(ankle_goal-knee_goal);normal=unit(np.cross(d1,d2));
  for bone,child,d in [(th,cl,d1),(cl,ft,d2)]:
   # Match the raw captured orientation near release, with the local
   # longitudinal axis aligned to the IK solution and no sudden twist.
   desired=basis(d,normal)@localframes[bone].T
   rg=rawpose[bone,:3,:3];rg=rot_between(rg@p[child,:3,3],d)@rg
   desired=Slerp([0,1],R.from_matrix(np.stack([desired,rg])))(twistweight).as_matrix()
   orient(p,bone,desired)
  orient(p,ft,foot_rotation)
 # Physical hip-height curve: impact deceleration and short compression.
 y0=raw[0,0,1,3];last=12;vy2=(raw[last+1,0,1,3]-raw[last-1,0,1,3])*25.;curve=CubicHermiteSpline([0.,.065,.24],[y0,y0-6.,raw[last,0,1,3]],[-190.,0.,vy2]);
 for i in range(1,last):seq[i,0,1,3]=float(curve(t[i]))
 # Bring the center of mass over each support foot and cushion the second
 # contact. No lateral displacement of the player root is introduced.
 sway=PchipInterpolator([0.,.075,.18,.27,.39,.49,.59,.70,.85,1.04],[0.,-5.,-13.,-11.,1.,12.,10.,4.,0.,0.]);
 # Rise smoothly to normal running hip height rather than follow a source
 # hip that would fully extend a longer Gothic leg in the second stance.
 recovery_y=PchipInterpolator([.24,.32,.40,.48,.56,.64,.72,.82,.94,1.04],[raw[12,0,1,3],92.,92.,89.8,90.8,92.4,94.2,96.,96.5,raw[-1,0,1,3]])
 for i in range(1,n-1):
  ti=min(t[i],1.04);p=seq[i];if_recovery=ti>=.24
  if if_recovery:p[0,1,3]=float(recovery_y(ti))
  g=global_mats(p,parents);p[1,:3,3]+=g[0,:3,:3].T@np.array([float(sway(ti)),0.,0.])
  # Small coherent whole-trunk response rather than flexing vertebrae.
  roll=float(sway(ti))*(-.50)
  for bone,w in [(2,.40),(4,.20),(6,-.28)]:
   g=global_mats(p,parents);orient(p,bone,R.from_euler('z',roll*w,degrees=True).as_matrix()@g[bone,:3,:3])
 # Target 1: the initial left support. Target 2: a real, grounded right
 # catching step from the measured second-step contact (0.42–0.61 s).
 L=g0[29,:3,3].copy();R0=g0[33,:3,3].copy();rl0=g0[28,:3,:3].copy();rr0=g0[32,:3,:3].copy();
 i2=22;R2=rawg[i2,33,:3,3].copy();R2[1]-=float(skin(rawg[i2])[foot_groups[1],1].min());R2[1]+=.15;rr2=rawg[i2,32,:3,:3].copy();
 def offset_release(anchor,rawgoal,a,b,ti):
  return rawgoal+(anchor-rawg[int(round(a*50)),29 if anchor is L else 33,:3,3])*(1-ease((ti-a)/(b-a)))
 def blendrot(a,b,w):return Slerp([0,1],R.from_matrix(np.stack([a,b])))(w).as_matrix()
 for i in range(1,n-1):
  ti=t[i];p=seq[i];r=rawg[i]
  # Keep IK through both release intervals; gradually match the source's
  # real plane/twist at the end, not one abrupt handoff frame.
  for th,cl,ft,toe in legs:
   side=-1. if th==26 else 1.;pole=unit((1-ease(ti/.08))*initial_poles[th]+ease(ti/.08)*unit(np.array([side*.055,0,1.])))
   late=ease((ti-.64)/.22);pole=unit((1-late)*pole+late*pole_at(r,th,cl,ft));twist=late
   rawgoal=r[toe,:3,3].copy();rot=r[ft,:3,:3].copy()
   if th==26:
    if ti<=.30:goal=L.copy();rot=blendrot(rl0,rot,ease((ti-.19)/.11))
    elif ti<.56:goal=offset_release(L,rawgoal,.30,.56,ti)
    else:goal=rawgoal
   else:
    if ti<=.055:goal=R0.copy();rot=rr0
    elif ti<.18:goal=offset_release(R0,rawgoal,.06,.18,ti);rot=blendrot(rr0,rot,ease((ti-.055)/.125))
    elif ti<.34:goal=rawgoal
    elif ti<.44:
     w=ease((ti-.34)/.10);goal=(1-w)*rawgoal+w*R2;rot=blendrot(rot,rr2,w)
    elif ti<=.58:goal=R2.copy();rot=rr2
    elif ti<.78:
     goal=offset_release(R2,rawgoal,.58,.78,ti);swing=np.clip((ti-.58)/.20,0.,1.);goal[1]+=10*np.sin(np.pi*swing)**2;rot=blendrot(rr2,rot,ease(swing))
    else:goal=rawgoal
   if ti>.88:
    w=ease((ti-.88)/(t[-1]-.88));g=global_mats(p,parents);goal=(1-w)*goal+w*g[toe,:3,3];rot=blendrot(rot,g[ft,:3,:3],w)
   ankle=goal-rot@p[toe,:3,3];solve(p,th,cl,ft,ankle,rot,pole,twist,r)
   group=foot_groups[0 if th==26 else 1]
   g=global_mats(p,parents);low=float(skin(g)[group,1].min())
   if low<-.75:
    adj=g[ft,:3,3].copy();adj[1]+=-low+.1;solve(p,th,cl,ft,adj,g[ft,:3,:3].copy(),pole,twist,r)
 # Choose the matching sprint phase after the true second support, not
 # the previously arbitrary phase 16. The captured pose at .62 s matched
 # the approved right support best near phase 22 (nearest measured joints).
 j0=31;j1=46;count=j1-j0;T=count/50.;phase0=22.;v0=(seq[j0,0,2,3]-seq[j0-1,0,2,3])*50.;z0=seq[j0,0,2,3];x0=seq[j0,0,0,3]
 seq=seq[:j1+1].copy();t0=np.arange(33)
 # Integrated phase velocity 16.7→50 frames/s, ending at phase 32.
 avg=(32.-phase0)/T;prate0=2*avg-50.
 for j in range(j0+1,j1+1):
  u=(j-j0)/count;w=ease(u);phase=np.clip(phase0+T*(prate0*u+(50.-prate0)*(u**3-.5*u**4)),phase0,32.)
  target=run[0].copy()
  for bone in range(len(names)):
   target[bone,:3,:3]=Slerp(t0,R.from_matrix(run[:,bone,:3,:3]))(phase).as_matrix();target[bone,:3,3]=PchipInterpolator(t0,run[:,bone,:3,3],axis=0)(phase)
  seq[j]=mix(seq[j],target,w);seq[j,0,2,3]=z0+T*(v0*u+(520.-v0)*(u**3-.5*u**4));seq[j,0,0,3]=x0*(1-w)
  p=seq[j]
  for th,cl,ft,group in [(26,27,28,foot_groups[0]),(30,31,32,foot_groups[1])]:
   g=global_mats(p,parents);low=float(skin(g)[group,1].min())
   if low<-.75:
    adj=g[ft,:3,3].copy();adj[1]+=-low+.1;solve(p,th,cl,ft,adj,g[ft,:3,:3].copy(),pole_at(g,th,cl,ft),1.,g)
 seq[0]=raw[0];endz=seq[-1,0,2,3];seq[-1]=run[0];seq[-1,0,2,3]=endz

 g=global_mats(seq,parents)
 print('left toe max support XY drift',np.max(np.linalg.norm(g[:16,29][:,[0,2],3]-g[0,29,[0,2],3],axis=1)))
 print('right toe max second support XY drift',np.max(np.linalg.norm(g[22:30,33][:,[0,2],3]-g[22,33,[0,2],3],axis=1)))
 print('right boot floor height t=.44–.60',np.round([skin(v)[foot_groups[1],1].min() for v in g[22:30]],1))
 print('hip X shift',np.round(g[::5,1,0,3],1));print('root y',np.round(seq[:13,0,1,3],1));print('floor min',min(skin(v)[:,1].min() for v in g))
 print('first knee delta xyz',np.round(g[1,[27,31],:3,3]-g[0,[27,31],:3,3],2))
 return seq
if __name__=='__main__':
 for mode in ('BASE','MAG'):
  p=np.load(out/f'MOCAP_balanced_{mode}.npz');seq=fix_contact(p['land'],p['run']);np.savez(out/f'MOCAP_contact2_{mode}.npz',jump=p['jump'],land=seq,run=p['run'])
