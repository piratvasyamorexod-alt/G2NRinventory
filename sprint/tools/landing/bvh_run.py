from rig import *
import re
def parse_bvh(path):
 txt=Path(path).read_text();h,m=txt.split('MOTION'); tokens=iter(re.findall(r'[^\s{}]+|[{}]',h))
 assert next(tokens)=='HIERARCHY'; names=[];parents=[];offsets=[];channels=[]
 def parse(p):
  k=next(tokens);n=next(tokens)
  if k=='End':n=names[p]+'_end'
  assert next(tokens)=='{'
  i=len(names);names.append(n);parents.append(p)
  assert next(tokens)=='OFFSET'; offsets.append([float(next(tokens)) for _ in range(3)])
  c=[];channels.append(c)
  while True:
   t=next(tokens)
   if t=='}':break
   if t=='CHANNELS':c.extend(next(tokens) for _ in range(int(next(tokens))))
   else:
    # push token via mutable iterator
    nonlocal_iter[0]=iter([t]+list(nonlocal_iter[0]))
    parse2(i)
 # simpler token index
 a=re.findall(r'[^\s{}]+|[{}]',h);idx=1
 def node(p):
  nonlocal idx
  k,n=a[idx:idx+2];idx+=2
  if k=='End':n=names[p]+'_end'
  assert a[idx]=='{';idx+=1
  i=len(names);names.append(n);parents.append(p);assert a[idx]=='OFFSET'
  offsets.append(list(map(float,a[idx+1:idx+4])));idx+=4;c=[];channels.append(c)
  while a[idx]!='}':
   if a[idx]=='CHANNELS':
    k=int(a[idx+1]);c.extend(a[idx+2:idx+2+k]);idx+=2+k
   else:node(i)
  idx+=1
 node(-1)
 lines=m.strip().splitlines();dt=float(lines[1].split()[-1]);data=np.array([list(map(float,l.split())) for l in lines[2:] if l.strip()])
 loc=np.tile(np.eye(4),(len(data),len(names),1,1));j=0
 for i,c in enumerate(channels):
  loc[:,i,:3,3]=offsets[i]
  ro=[];ax=''
  for k in c:
   if k.endswith('position'):loc[:,i,'XYZ'.index(k[0]),3]+=data[:,j]
   else:ax+=k[0];ro.append(data[:,j])
   j+=1
  if ro:loc[:,i,:3,:3]=R.from_euler(ax,np.array(ro).T,degrees=True).as_matrix()
 return names,parents,loc,dt
if __name__=='__main__':
 for f in Path(__file__).parent.joinpath('mocap').glob('*.bvh'):
  names,p,l,dt=parse_bvh(f);g=global_mats(l,p);x=g[:,:,:3,3]*5.644444
  v=x[-1,0]-x[0,0];v[1]=0;s=np.linalg.norm(v)/((len(x)-1)*dt);u=v/np.linalg.norm(v)
  print(f.name,len(x),'speed',round(s,1),'forward',u,'knee max elevation to hip',[(i,round(np.max(x[:,names.index(i+'Leg'),1]-x[:,names.index(i+'UpLeg'),1]),1)) for i in ['Left','Right']])
