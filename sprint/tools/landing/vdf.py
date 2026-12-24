"""Merge verified CI VDF code with the eight locally compiled animation entries."""
from pathlib import Path
import struct,sys,hashlib
DIR=0x80000000;LAST=0x40000000
def read_vdf(path):
 d=Path(path).read_bytes()
 sig=d[256:272];assert sig.startswith(b'PSVDSC_V2.00'),sig
 n,nfiles,ts,size,offset,version=struct.unpack_from('<6I',d,272)
 assert version==80 and 0<n<100000 and offset+80*n<=len(d)
 entries=[]
 for i in range(n):
  off=offset+i*80;name=d[off:off+64].split(b'\0')[0].strip().decode('ascii')
  a,b,t,attr=struct.unpack_from('<4I',d,off+64);entries.append((name,a,b,t,attr))
 files={};seen=set()
 def visit(index,prefix):
  while True:
   assert index not in seen and index<len(entries);seen.add(index)
   name,a,b,t,attr=entries[index];path=prefix+(name,)
   if t&DIR:visit(a,path)
   else:
    assert a>=offset+80*n and a+b<=len(d)
    files[path]=(d[a:a+b],attr)
   if t&LAST:break
   index+=1
 visit(0,())
 assert len(files)==nfiles and len(seen)==n
 return sig,ts,files
def write_vdf(path,sig,ts,files):
 tree={}
 for name,value in files.items():
  sub=tree
  for x in name[:-1]:sub=sub.setdefault(x,{})
  assert name[-1] not in sub
  sub[name[-1]]=value
 entries=[];payload=[]
 def emit(sub):
  items=sorted(sub.items());start=len(entries)
  entries.extend([None]*len(items))
  for j,(name,value) in enumerate(items):
   last=LAST if j==len(items)-1 else 0
   if isinstance(value,dict):
    a=emit(value);entries[start+j]=(name,a,0,DIR|last,0)
   else:
    b,attr=value;idx=len(payload);payload.append(b)
    entries[start+j]=(name,idx,len(b),last,attr)
  return start
 emit(tree);head=296+80*len(entries)
 pos=[];p=head
 for x in payload:pos.append(p);p+=len(x)
 catalog=b''.join(name.encode('ascii').ljust(64,b' ')+struct.pack('<4I',a if t&DIR else pos[a],b,t,attr) for name,a,b,t,attr in entries)
 comment=b'G2NRSprint 0.3.2 | Y toggle | Gothic II Union'
 header=comment.ljust(256,b'\x1a')+sig+struct.pack('<6I',len(entries),len(payload),ts,p-head,296,80)
 Path(path).write_bytes(header+catalog+b''.join(payload))
 sig2,ts2,got=read_vdf(path);assert got==files
 print('verified',path,'files',len(got), 'sha256',hashlib.sha256(Path(path).read_bytes()).hexdigest())
 for name,(b,attr) in got.items():print('/'.join(name),len(b))
if __name__=='__main__':
 code,output=sys.argv[1:3]
 sig,ts,files=read_vdf(code)
 # Only the native code and its required Union API are accepted from the CI artifact.
 for path,(data,attr) in files.items():
  assert path[:2]==('SYSTEM','AUTORUN') and path[-1].endswith('.DLL'),path
  assert data[:2]==b'MZ'
 assert any(path[-1]=='G2NRSPRINT.DLL' for path in files)
 for f in sorted((Path(__file__).parent/'sprint-overlay-v10').glob('*')):
  name=('_WORK','DATA','ANIMS','_COMPILED',f.name.upper())
  assert name not in files
  files[name]=(f.read_bytes(),32)
 assert sum(1 for path in files if path[:4]==('_WORK','DATA','ANIMS','_COMPILED'))==8
 write_vdf(output,sig,ts,files)
