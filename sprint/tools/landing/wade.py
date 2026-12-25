"""Forward wading gait: shorter grounded stride, water resistance and arm counterbalance."""
from landing import *
from brake import solve, orient, interp_rot, unit
from retarget_mocap import rot_between
from PIL import Image,ImageDraw,ImageFont
from scipy.interpolate import CubicSpline
from scipy.spatial.transform import RotationSpline
import time
FPS=50
N=34
DIST=158.4
_,walk=decode(src/'HUMANS-S_WALKL.MAN')
_,water=decode(src/'HUMANS-S_WALKWL.MAN')
def sample(data,phases):
 x=np.linspace(0,1,len(data));o=np.tile(np.eye(4),(len(phases),len(names),1,1))
 for i in range(len(names)):
  o[:,i,:3,:3]=Slerp(x,R.from_matrix(data[:,i,:3,:3]))(phases).as_matrix()
  o[:,i,:3,3]=PchipInterpolator(x,data[:,i,:3,3],axis=0)(phases)
 return o
t=np.linspace(0,1,N);natural=sample(walk,t);heavy=sample(water,t)
# Use the natural arm mechanics, with attenuated wading resistance and modest
# trunk pitch. The legs are solved against explicit fixed waterbed contacts.
seq=np.stack([mix(a,b,.43) for a,b in zip(natural,heavy)])
legs=[(26,27,28,29),(30,31,32,33)]
gw=global_mats(walk,parents)
flat=[gw[4,28,:3,:3],gw[16,32,:3,:3]]
for i,phase in enumerate(t):
 p=seq[i]
 p[0,0,3]=0.;p[0,1,3]=83.5+3.8*np.sin(2*np.pi*phase)**2;p[0,2,3]=DIST*(phase-.023*np.sin(4*np.pi*phase))
 p[1,0,3]=0.
 p[1,2,3]=-3.5 # pelvis aligned to trunk, not collapsed backwards
 # Transfer mass over the stance leg in real world axes, not a local
 # pelvis axis (the native root basis is rotated). Stay centered over
 # both feet during the short double-support phase.
 g=global_mats(p,parents);desired_x=-5.0*np.sin(2*np.pi*phase)
 p[1,:3,3]+=g[0,:3,:3].T@np.array([desired_x-g[1,0,3],0.,0.])
 g=global_mats(p,parents);axis=g[6,:3,3]-g[1,:3,3];pitch=np.degrees(np.arctan2(axis[2],axis[1]));target=23.+4.0*np.cos(4*np.pi*phase)
 orient(p,1,R.from_euler('x',(target-pitch)*.40,degrees=True).as_matrix()@g[1,:3,:3])
 g=global_mats(p,parents);axis=g[6,:3,3]-g[1,:3,3];pitch=np.degrees(np.arctan2(axis[2],axis[1]))
 orient(p,2,R.from_euler('x',(target-pitch)*.8,degrees=True).as_matrix()@g[2,:3,:3])
 # Upper body follows the loaded hip, subtle lateral weight shift.
 g=global_mats(p,parents);d=g[6,:3,3]-g[1,:3,3];roll=np.degrees(np.arctan2(-d[0],d[1]));target_roll=3.0*np.sin(2*np.pi*phase)
 orient(p,2,R.from_euler('z',(target_roll-roll)*.75,degrees=True).as_matrix()@g[2,:3,:3])
 # Arms actively reach into the water, press back past the waist and
 # recover with a bent elbow. The underlying native pose supplies stable
 # shoulder sockets and wrist anatomical twist, not the hand trajectory.
 for bone in (8,9,10,11,12,15,16,17,18,19):
  p[bone,:3,:3]=interp_rot(natural[i,bone,:3,:3],heavy[i,bone,:3,:3],.65)
 g=global_mats(p,parents)
 orient(p,4,R.from_euler('y',3.3*np.cos(2*np.pi*phase),degrees=True).as_matrix()@g[4,:3,:3])
 # Periodic trajectories in hip-relative world space. Each hand moves
 # substantially backwards on the loaded sweep (not merely held forward).
 g=global_mats(p,parents);hip=g[1,:3,3].copy()
 for j,(up,el,hand) in enumerate([(9,10,11),(16,17,18)]):
  sign=-1. if j==0 else 1.
  u=(phase+.5*j+.10)%1.
  # Reach, resist, push behind, recover. Smooth periodic position.
  k=[0.,.14,.36,.53,.70,.87,1.]
  xx=CubicSpline(k,[30,37,42,33,26,27,30],bc_type='periodic')(u)
  yy=CubicSpline(k,[23,15,4,0,13,24,23],bc_type='periodic')(u)
  zz=CubicSpline(k,[39,43,12,-22,-9,24,39],bc_type='periodic')(u)
  target_hand=hip+np.array([sign*xx,yy,zz])
  ref_arm=global_mats(p,parents);shoulder=ref_arm[up,:3,3]
  la=np.linalg.norm(p[el,:3,3]);lb=np.linalg.norm(p[hand,:3,3]);direction=unit(target_hand-shoulder)
  distance=min(la+lb-1.6,max(abs(la-lb)+1.2,np.linalg.norm(target_hand-shoulder)))
  # Elbows spread modestly to resist water, with a rearward anatomical pole.
  pole=unit(np.array([sign*.65,-.45,-.58]));bend=unit(pole-direction*(pole@direction))
  proj=(la*la+distance*distance-lb*lb)/(2*distance)
  elbow=shoulder+direction*proj+bend*np.sqrt(max(0,la*la-proj*proj))
  h=shoulder+direction*distance
  for bone,child,v in [(up,el,elbow-shoulder),(el,hand,h-elbow)]:
   r=ref_arm[bone,:3,:3];orient(p,bone,rot_between(r@p[child,:3,3],v)@r)
  # Wrist follows the forearm, so hands never flip through the arm.
  gg=global_mats(p,parents)
  wrist=gg[el,:3,:3]@ref_arm[el,:3,:3].T@ref_arm[hand,:3,:3]
  orient(p,hand,wrist)
 ref=global_mats(p,parents).copy()
 for j,(th,cl,ft,toe) in enumerate(legs):
  phi=phase-(.5*j);k=np.floor(phi);u=phi-k
  anchor=50.+DIST*(k+.5*j)
  sign=-1. if j==0 else 1.
  if u<=.54:
   q=u/.54
   # Rolling heel, fixed toe throughout the support. No slide.
   toe_z=anchor;floor=.25
   pitch=-8.*max(0.,1-u/.10)**2+26.*max(0.,(u-.37)/.17)**2
  else:
   v=(u-.54)/.46;e=v*v*(3.-2.*v)
   toe_z=anchor+DIST*e
   floor=.25+17.5*np.sin(np.pi*v)**1.5
   pitch=26.*(1-v)-8.*v-12.*np.sin(np.pi*v)
  rot=R.from_euler('x',pitch,degrees=True).as_matrix()@flat[j]
  goal=np.array([sign*12.7,5.5,toe_z]);kp=unit(np.array([sign*.035,0.,1.]))
  # Align the actual sole to the prescribed bed/swing height.
  for rep in range(3):
   solve(p,th,cl,ft,toe,goal,rot,kp,ref)
   low=skin(global_mats(p,parents))[foot_groups[j],1].min()
   goal[1]+=float(floor-low)
# Single cyclic endpoint, including rotation and pelvis; keep accumulated travel.
for bone in (8,9,10,11,12,15,16,17,18,19):
 q=R.from_matrix(seq[:-1,bone,:3,:3]).as_quat()
 for i in range(1,len(q)):
  if np.dot(q[i-1],q[i])<0:q[i]*=-1
 sm=gaussian_filter1d(q,1.3,axis=0,mode='wrap');sm/=np.linalg.norm(sm,axis=1)[:,None]
 seq[:-1,bone,:3,:3]=R.from_quat(sm).as_matrix()
seq[-1]=seq[0];seq[-1,0,2,3]=DIST
g=global_mats(seq,parents)
sole=np.array([[skin(f)[group,1].min() for group in foot_groups] for f in g])
np.savez(root/'wade_preview_v5.npz',seq=seq,original=water)
print('duration',(N-1)/FPS,'speed',DIST*FPS/(N-1),'sole min/max',sole.min(),sole.max(),flush=True)
for j,ft in enumerate((29,33)):
 phase=t-.5*j;q=phase-np.floor(phase);m=(q>=.12)&(q<.40);print('support toe xyz range',j,np.ptp(g[m,ft,:3,3],axis=0).round(2),flush=True)
# Compare same preview style as the previous sprint. No source game textures
# are redistributed; render the locally supplied armor geometry.
W,H=1080,360;sc=1.30;ground=310
font='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf';bold='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
F=lambda s:ImageFont.truetype(font,s);B=lambda s:ImageFont.truetype(bold,s)
colors=np.array([[136,108,76],[105,77,50],[174,155,113],[61,64,61],[119,94,66],[91,82,63],[117,91,61],[92,73,54],[114,103,87]])
def panel(im,gg,x0,angle,waterlevel=76):
 d=ImageDraw.Draw(im);center=gg[0,:3,3].copy();center[1]=0.;v=skin(gg)-center
 rad=np.radians(angle);horiz=np.array([np.sin(rad),0,np.cos(rad)]);depth=np.array([-np.cos(rad),0,np.sin(rad)])
 xy=np.c_[x0+180+sc*(v@horiz),ground-sc*v[:,1]];z=v@depth
 d.line((x0+12,ground,x0+348,ground),fill=(83,100,103),width=2)
 tri=v[faces];n=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]);n/=np.maximum(np.linalg.norm(n,axis=1)[:,None],1e-8);light=np.array([-.35,.75,.56]);shade=np.clip(.5+.5*np.abs(n@light),.45,1.);order=np.argsort(np.mean(z[faces],axis=1))
 for k in order:
  col=tuple(np.clip(colors[mats[k]%len(colors)]*shade[k],0,255).astype(int));d.polygon([tuple(pt) for pt in xy[faces[k]]],fill=col)
 hp=gg[6,:3,3]-center;hx=x0+180+sc*(hp@horiz);hy=ground-sc*hp[1]
 # The armor mesh does not include the separate head visual.
 d.ellipse((hx-9,hy-19,hx+9,hy+5),fill=(161,128,95),outline=(93,72,49),width=1)
 # Transparent water, leaving feet visible for review.
 overlay=Image.new('RGBA',(W,H),(0,0,0,0));od=ImageDraw.Draw(overlay);wy=int(ground-sc*waterlevel)
 od.rectangle((x0+12,wy,x0+348,ground),fill=(35,126,150,60));od.line((x0+12,wy,x0+348,wy),fill=(92,181,190,155),width=2)
 im.paste(overlay,(0,0),overlay)
out=root/'wade-preview-v5-frames';out.mkdir(exist_ok=True)
frames=[]
# New gait repeated twice; original progresses at original rate. The character
# is camera-centred but the grid moves, reflecting different actual speed.
for idx in range(76):
 time_sec=idx/50;np_new=(idx%(N-1));og=sample(water,np.array([(time_sec/1.4)%1]))[0]
 im=Image.new('RGB',(W,H),(24,30,32));d=ImageDraw.Draw(im)
 d.text((W//2,13),'ДВИЖЕНИЕ ВБРОД · V5',font=B(21),anchor='mt',fill=(239,236,227))
 for x,label in [(0,'Оригинал · 1,53 м/с'),(360,'Новый · 2,40 м/с'),(720,'Новый · 3/4')]:
  d.text((x+180,52),label,anchor='mm',font=F(16),fill=(186,204,205))
 panel(im,global_mats(og,parents),0,0)
 panel(im,g[np_new],360,0)
 panel(im,g[np_new],720,42)
 d=ImageDraw.Draw(im);d.line((360,45,360,331),fill=(65,77,80));d.line((720,45,720,331),fill=(65,77,80))
 d.text((W//2,341),'Перенос массы на опорную ногу · упругий шаг · толчок',anchor='mm',font=F(14),fill=(194,208,204))
 frames.append(im);im.save(out/f'{idx:03}.png')
frames[12].save(root/'wade-preview-v5-frame.png')
frames[::2][0].save(root/'wade-preview-v5.gif',save_all=True,append_images=frames[::2][1:],duration=40,loop=0,disposal=2)
