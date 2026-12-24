"""Surface-sprint fallback: preserve original animation data, change only timing.

Inputs: legally owned Gothic II S_SWIMF MAN and HUMANS.MSB, plus existing
G2NRSprint 0.3.0 overlay. Source game data is not included in this script.
"""
from pathlib import Path
import struct,sys,hashlib
def chunks(data):
 p=0
 while p<len(data):
  t,n=struct.unpack_from('<HI',data,p);p+=6
  assert p+n<=len(data)
  yield t,data[p:p+n];p+=n
 assert p==len(data)
def chunk(t,data):return struct.pack('<HI',t,len(data))+data
def retime(man_path,msb_path,existing_dir,output_dir,rate=35.0):
 out=Path(output_dir);out.mkdir(parents=True,exist_ok=True)
 existing=Path(existing_dir)
 for f in existing.iterdir():
  if f.is_file() and f.name not in ('G2NR_SPRINT-S_SWIMF.MAN','G2NR_SPRINT.MSB'):
   (out/f.name).write_bytes(f.read_bytes())
 original=list(chunks(Path(man_path).read_bytes()))
 hdr=next(b for t,b in original if t==0xa020)
 off=hdr.index(b'\n',2)+1
 assert hdr[2:off-1]==b'S_SWIMF'
 layer,frames,n,fps,sourcefps=struct.unpack_from('<III2f',hdr,off)
 assert layer==1 and frames==30 and fps==25.0 and sourcefps==25.0
 newhdr=bytearray(hdr);struct.pack_into('<2f',newhdr,off+12,rate,rate)
 man=b''.join(chunk(t,newhdr if t==0xa020 else b) for t,b in original)
 dest=out/'G2NR_SPRINT-S_SWIMF.MAN';dest.write_bytes(man)
 # The entire original compressed motion sample payload and all node indices
 # are identical; no bone transforms, IK, or geometry have been rebuilt.
 got=list(chunks(man))
 assert [(t,b) for t,b in got if t!=0xa020]==[(t,b) for t,b in original if t!=0xa020]
 assert hdr[:off+12]+hdr[off+20:]==bytes(newhdr[:off+12]+newhdr[off+20:])
 native=list(chunks(Path(msb_path).read_bytes()))
 i=next(i for i,(t,b) in enumerate(native) if t==0xf520 and b.split(b'\n')[0]==b'S_SWIMF')
 t,b=native[i];assert struct.unpack_from('<3f',b,len(b)-12)==(25.,0.,1.)
 newdef=b[:-12]+struct.pack('<3f',rate,0.,1.)
 events=native[i+1:i+5];assert [t for t,b in events]==[0xf5a0,0xf5a1,0xf5a1,0xf5af]
 assert all(b'SWIM\n' in b for t,b in events if t==0xf5a1)
 old=list(chunks((existing/'G2NR_SPRINT.MSB').read_bytes()))
 j=next(j for j,(t,b) in enumerate(old) if t==0xf520 and b.split(b'\n')[0]==b'S_SWIMF')
 # In the previous overlay the swim definition is last.
 assert [t for t,b in old[j+1:j+5]]==[0xf5a0,0xf5a1,0xf5a1,0xf5af]
 assert [t for t,b in old[j+5:]]==[0xf5ff,0xf2ff,0xffff]
 all_chunks=old[:j]+[(0xf520,newdef)]+events+old[j+5:]
 (out/'G2NR_SPRINT.MSB').write_bytes(b''.join(chunk(t,b) for t,b in all_chunks))
 assert all((out/f.name).read_bytes()==f.read_bytes() for f in existing.iterdir() if f.is_file() and f.name not in ('G2NR_SPRINT-S_SWIMF.MAN','G2NR_SPRINT.MSB'))
 print('Original poses byte-identical; fps',fps,'->',rate,'native sound events preserved')
 print('Samples SHA-256',hashlib.sha256(next(b for t,b in got if t==0xa090)).hexdigest())
if __name__=='__main__':retime(*sys.argv[1:5])
