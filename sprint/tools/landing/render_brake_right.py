from landing import *
from PIL import Image,ImageDraw,ImageFont
import subprocess
out=root/'brake-right-preview-frames';out.mkdir(exist_ok=True)
W,H=1120,410;ground=340;sc=1.28;bg=(27,29,30);font='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf';bold='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf';F=lambda s:ImageFont.truetype(font,s);B=lambda s:ImageFont.truetype(bold,s)
colors=np.array([[136,108,76],[105,77,50],[174,155,113],[61,64,61],[119,94,66],[91,82,63],[117,91,61],[92,73,54],[114,103,87]])
sequences=[]
for m in ('BASE','MAG'):
 q=np.load(root/f'brake_right_{m}.npz');s=q['stop'];r=q['run'];pre=r[:17].copy();pre[:,0,2,3]-=pre[-1,0,2,3];post=np.repeat(s[-1:],20,axis=0);seq=np.concatenate([pre,s[1:],post],axis=0);sequences.append(global_mats(seq,parents))
def draw_view(d,verts,gg,x0,magic):
 cx=x0+285;horizontal=np.array([0,0,1.]);depth=np.array([-1,0,0]);xy=np.c_[cx+sc*(verts@horizontal),ground-sc*verts[:,1]];z=verts@depth
 d.line((x0+15,ground,x0+545,ground),fill=(101,107,103),width=2)
 for zz in range(-200,200,40):
  x=cx+sc*zz;d.line((x,ground,x,ground+5),fill=(83,86,83),width=1)
 d.line((cx,ground-13,cx,ground+15),fill=(205,170,102),width=2)
 tri=verts[faces];n=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]);n/=np.maximum(np.linalg.norm(n,axis=1)[:,None],1e-8);light=np.array([-.35,.75,.56]);shade=np.clip(.52+.48*np.abs(n@light),.45,1.);order=np.argsort(np.mean(z[faces],axis=1));
 for i in order:
  px=xy[faces[i]];col=tuple(np.clip(colors[mats[i]%len(colors)]*shade[i],0,255).astype(int));d.polygon([tuple(v) for v in px],fill=col)
 hp=gg[6,:3,3];hx=cx+sc*hp[2];hy=ground-sc*hp[1];
 if verts[:,1].max()<gg[6,1,3]+8:d.ellipse((hx-9,hy-14,hx+9,hy+8),fill=(174,145,111),outline=(91,72,54),width=1)
 if magic:
  hand=gg[18,:3,3];hx=cx+sc*hand[2];hy=ground-sc*hand[1];d.ellipse((hx-5,hy-5,hx+5,hy+5),fill=(100,218,246))
frames=[]
for j in range(len(sequences[0])):
 im=Image.new('RGB',(W,H),bg);d=ImageDraw.Draw(im);d.text((20,13),'ТОРМОЖЕНИЕ ПОСЛЕ СПРИНТА',font=B(21),fill=(238,236,227));d.text((20,40),'Бег → два укорачивающихся шага → стойка',font=F(16),fill=(176,185,180));d.line((560,77,560,365),fill=(70,75,73),width=2)
 for i,seq in enumerate(sequences):
  g=seq[j];d.text((280+i*560,76),'Обычный бег' if i==0 else 'С магией',font=F(16),anchor='mm',fill=(180,188,183));draw_view(d,skin(g),g,i*560,i==1)
 label='СПРИНТ' if j<17 else 'W ОТПУЩЕНА · ТОРМОЗИМ' if j<42 else 'ОСТАНОВКА';d.text((W//2,385),label,font=B(18),anchor='mm',fill=(231,216,179));im.save(out/f'{j:03}.png');frames.append(im)
frames[24].save(root/'brake-right-preview-frame.png');frames[::2][0].save(root/'brake-right-preview.gif',save_all=True,append_images=frames[::2][1:],duration=40,loop=0,disposal=2)
subprocess.run(['ffmpeg','-v','error','-y','-framerate','50','-i',str(out/'%03d.png'),'-frames:v',str(len(frames)),'-c:v','libx264','-pix_fmt','yuv420p','-crf','19',str(root/'brake-right-preview.mp4')],check=True)
