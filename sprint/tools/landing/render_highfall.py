from landing import *
from PIL import Image,ImageDraw,ImageFont
import subprocess,os
out=root/'preview';out.mkdir(exist_ok=True)
q=np.load(root/'highfall_BASE.npz');land=q['land'];run=q['run'];
# Visualize the real rig from two views, including a short descent and
# continuation into the exact approved cycle. Ground reference moves under feet.
pre=np.repeat(land[:1],14,axis=0);u=np.linspace(0,1,len(pre));pre[:,0,1,3]+=42*(1-u*u);pre[:,0,2,3]=np.linspace(-28,0,len(pre));end=run[1:].copy();end[:,0,2,3]+=land[-1,0,2,3]-run[0,0,2,3];poses=np.concatenate([pre,land[1:],end],axis=0);g=global_mats(poses,parents)
W,H=860,510; bg=(27,29,30); font='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf';bold='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf';F=lambda s:ImageFont.truetype(font,s);B=lambda s:ImageFont.truetype(bold,s)
colors=np.array([[136,108,76],[105,77,50],[174,155,113],[61,64,61],[119,94,66],[91,82,63],[117,91,61],[92,73,54],[114,103,87]])
def draw_view(d,verts,gg,angle,cx,ground):
 c,s=math.cos(angle),math.sin(angle);horizontal=np.array([c,0,s]);depth=np.array([-s,0,c]);scale=1.70;rootp=gg[0,:3,3].copy();rootp[1]=0;v=verts-rootp;xy=np.c_[cx+scale*(v@horizontal),ground-scale*v[:,1]];z=v@depth
 # project road stripes with fixed world distance; track character smoothly.
 for zz in range(-150,600,40):
  x=cx+scale*((np.array([0,0,zz])-rootp)@horizontal)
  if cx-190<x<cx+190:d.line((int(x),ground,int(x),ground+5),fill=(83,86,83),width=1)
 d.line((cx-190,ground,cx+190,ground),fill=(101,107,103),width=2)
 tri=verts[faces];n=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]);n/=np.maximum(np.linalg.norm(n,axis=1)[:,None],1e-8);light=np.array([-.35,.75,.56]);shade=np.clip(.52+.48*np.abs(n@light),.45,1.);order=np.argsort(np.mean(z[faces],axis=1));
 for i in order:
  px=xy[faces[i]];col=tuple(np.clip(colors[mats[i]%len(colors)]*shade[i],0,255).astype(int));d.polygon([tuple(v) for v in px],fill=col)
 # Gothic leather armor has no head mesh. Draw the head only if uncovered;
 # use the actual head joint and native height as the reference.
 hp=gg[6,:3,3]-rootp;headx=cx+scale*(hp@horizontal);heady=ground-scale*hp[1];
 if verts[:,1].max()<gg[6,1,3]+8:d.ellipse((headx-14,heady-22,headx+14,heady+12),fill=(174,145,111),outline=(91,72,54),width=1)
frames=[]
for j,gg in enumerate(g):
 im=Image.new('RGB',(W,H),bg);d=ImageDraw.Draw(im);d.text((20,14),'СРЕДНЕЕ ПРИЗЕМЛЕНИЕ  ·  ПРОТОТИП',font=B(21),fill=(238,236,227));d.text((20,43),'Падение → амортизация → набор скорости',font=F(16),fill=(176,185,180));d.line((430,81,430,449),fill=(70,75,73),width=2);v=skin(gg)
 draw_view(d,v,gg,math.pi/2,215,428);draw_view(d,v,gg,math.pi*.22,645,428)
 d.text((215,80),'В профиль',font=F(15),anchor='mm',fill=(180,188,183));d.text((645,80),'3/4 спереди',font=F(15),anchor='mm',fill=(180,188,183))
 label='Падение' if j<len(pre) else 'Амортизация и замедленный шаг' if j<len(pre)+18 else 'Восстановление скорости' if j<len(pre)+len(land)-1 else 'Спринт';d.text((W//2,475),label,font=B(18),anchor='mm',fill=(211,220,210));frames.append(im);im.save(out/f'{j:03}.png')
frames[18].save(root/'highfall-preview-frame.png');frames[::2][0].save(root/'highfall-preview.gif',save_all=True,append_images=frames[::2][1:],duration=40,loop=0,disposal=2)
subprocess.run(['ffmpeg','-v','error','-y','-framerate','50','-i',str(out/'%03d.png'),'-c:v','libx264','-pix_fmt','yuv420p','-crf','19',str(root/'highfall-preview.mp4')],check=True)
