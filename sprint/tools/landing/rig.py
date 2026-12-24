import numpy as np, struct
from scipy.spatial.transform import Rotation as R
from pathlib import Path
base=Path(__file__).parent/'extracted'
def chunks(d):
 p=0
 while p+6<=len(d):
  t,n=struct.unpack_from('<HI',d,p);yield t,d[p+6:p+6+n];p+=6+n
def load_mdh(f):
 d=dict(chunks(Path(f).read_bytes()))[0xd100]
 p=6; names=[]; parents=[]; mats=[]
 for i in range(struct.unpack_from('<H',d,4)[0]):
  e=d.index(b'\n',p);nm=d[p:e].decode();p=e+1;parent=struct.unpack_from('<h',d,p)[0];m=np.array(struct.unpack_from('<16f',d,p+2)).reshape(4,4);p+=66
  names.append(nm);parents.append(parent);mats.append(m)
 bbox=struct.unpack_from('<6f',d,p); cbox=struct.unpack_from('<6f',d,p+24);rt=struct.unpack_from('<3f',d,p+48); cs=struct.unpack_from('<I',d,p+60)[0]
 return names,parents,np.array(mats),bbox,cbox,rt,cs
def load_man(f):
 data=dict(chunks(Path(f).read_bytes()));h=data[0xa020];e=h.index(b'\n',2);name=h[2:e].decode();p=e+1
 layer,nframes,nn,fps,fs,mins,scale=struct.unpack_from('<III4f',h,p);p+=28
 bbox=struct.unpack_from('<6f',h,p);p+=24;next=h[p:].split(b'\n')[0].decode()
 s=data[0xa090];cs=struct.unpack_from('<I',s,0)[0];nodes=np.array(struct.unpack_from('<%dI'%nn,s,4));p=4+4*nn
 samples=np.frombuffer(s[p:],dtype='<u2').reshape(nframes,nn,6).astype(float)
 xyz=(samples[:,:,:3]-32767)*2.1/65535
 w=np.sqrt(np.clip(1-np.sum(xyz*xyz,axis=-1),0,1))
 q=np.concatenate([xyz,w[:,:,None]],-1);q/=np.linalg.norm(q,axis=-1,keepdims=True)
 pos=samples[:,:,3:]*scale+mins
 m=np.tile(np.eye(4),(nframes,nn,1,1));m[:,:,:3,:3]=R.from_quat(q.reshape((-1,4))).as_matrix().reshape(nframes,nn,3,3);m[:,:,:3,3]=pos
 return dict(name=name,layer=layer,frames=nframes,nodes=nodes,fps=fps,sourcefps=fs,cs=cs,bbox=bbox,next=next,local=m,data=data)
def all_local(ani,bind):
 out=np.tile(bind,(ani['frames'],1,1,1))
 out[:,ani['nodes']]=ani['local'];return out
def global_mats(loc,parents):
 out=np.empty_like(loc)
 for i,p in enumerate(parents):
  out[...,i,:,:]=loc[...,i,:,:] if p<0 else out[...,p,:,:]@loc[...,i,:,:]
 return out
if __name__=='__main__':
 names,parents,bind,bb,cb,rt,cs=load_mdh(base/'HUMANS.MDH');print('cs',hex(cs),'root trans',rt)
 g=global_mats(bind,parents)
 for i,n in enumerate(names):
  if n.startswith('BIP'):print(i,n,np.round(g[i,:3,3],1))
 for f in ['HUMANS-S_RUNL.MAN','HUMANS_SPRINT-S_RUNL.MAN']:
  ani=load_man(base/f);m=all_local(ani,bind);glob=global_mats(m,parents)
  print(f,ani['frames'],ani['fps'],'root positions',np.round(m[:,0,:3,3],1))
  for j in [0,ani['frames']//4,ani['frames']//2,ani['frames']-1]:
   print('frame',j,'pelvis',np.round(glob[j,1,:3,3],1),'L foot',np.round(glob[j,28,:3,3],1),'R foot',np.round(glob[j,32,:3,3],1),'head',np.round(glob[j,6,:3,3],1))
