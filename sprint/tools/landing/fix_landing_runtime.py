"""Correct compiled landing animation envelopes without changing the approved mocap samples."""
from landing import *
import shutil

def fix_man(source,destination,blend_in=0.05,blend_out=0.12):
    ani,loc=decode(source)
    g=global_mats(loc,parents)
    # Same root-relative skinned envelope convention as the existing sprint.
    geometry=np.stack([skin(k) for k in g])-g[:,0,None,:3,3]
    bbox=np.r_[geometry.min(axis=(0,1)),geometry.max(axis=(0,1))]
    data=[]
    for key,body in chunks(Path(source).read_bytes()):
        if key==0xa020:
            header=bytearray(body); offset=header.index(b'\n',2)+1+struct.calcsize('<III4f')
            struct.pack_into('<6f',header,offset,*bbox);body=bytes(header)
        elif key==0xa010:
            body=body.replace(b'0.10 0.06 M.',f'{blend_in:.2f} {blend_out:.2f} M.'.encode())
        data.append(chunk(key,body))
    Path(destination).write_bytes(b''.join(data))
    a,new_loc=decode(destination)
    assert np.array_equal(loc,new_loc)
    assert np.allclose(a['bbox'],bbox,atol=.00002)
    print(source.name,'old bbox',ani['bbox'],'new bbox',tuple(round(v,3) for v in a['bbox']),'pose samples byte-identical')

def fix_msb(source,destination,blend_in=0.05,blend_out=0.12):
    data=[];num=0
    for key,body in chunks(Path(source).read_bytes()):
        if key==0xf520 and body.startswith((b'T_JUMP_2_RUNL\n',b'T_JUMP_2_MAGRUNL\n')):
            offset=body.index(b'\n')+1+4; offset=body.index(b'\n',offset)+1
            assert np.allclose(struct.unpack_from('<2f',body,offset),[.1,.06])
            b=bytearray(body);struct.pack_into('<2f',b,offset,blend_in,blend_out);body=bytes(b);num+=1
        data.append(chunk(key,body))
    assert num==2
    Path(destination).write_bytes(b''.join(data))

if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser();p.add_argument('source',type=Path);p.add_argument('destination',type=Path);p.add_argument('--blend-in',type=float,default=0.05);p.add_argument('--blend-out',type=float,default=.12);args=p.parse_args();args.destination.mkdir(parents=True,exist_ok=True)
    for f in args.source.iterdir():
        dest=args.destination/f.name
        if f.suffix=='.MAN':fix_man(f,dest,args.blend_in,args.blend_out)
        elif f.suffix=='.MSB':fix_msb(f,dest,args.blend_in,args.blend_out)
        else:shutil.copyfile(f,dest)
