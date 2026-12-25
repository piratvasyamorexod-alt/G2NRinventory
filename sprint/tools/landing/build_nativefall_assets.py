"""Convert approved V5 pose samples to existing base ID T_FALLDN_2_RUNL.
The two overlay variants are mutually exclusive. No new animation IDs.
"""
from rig import *
import shutil
root=Path(__file__).parent
old=root/'mocap_assets';v5=root/'mocap_assets_036';out=root/'nativefall_assets_037';out.mkdir(exist_ok=True)
def chunk(k,d):return struct.pack('<HI',k,len(d))+d
base=list(chunks((old/'G2NR_SPRINT_LAND.MSB').read_bytes()));ln=lambda s:s.encode('ascii')+b'\n'
# Verify ID matches stock animation, including normal native acrobatics override.
base_stock=list(chunks((root/'extracted/HUMANS.MSB').read_bytes()));assert any(k==0xf540 and d.startswith(b'T_FALLDN_2_RUNL\n') for k,d in base_stock)
assert any(k==0xf520 and d.startswith(b'T_FALLDN_2_RUNL\n') for k,d in chunks((root/'extracted/HUMANS_ACROBATIC.MSB').read_bytes()))
for mag in (False,True):
 overlay='G2NR_SPRINT_MFALL' if mag else 'G2NR_SPRINT_FALL';srcname='T_G2NR_FALL_2_MAGRUNL' if mag else 'T_G2NR_FALL_2_RUNL';name='T_FALLDN_2_RUNL';nextname='S_MAGRUNL' if mag else 'S_RUNL';src=v5/f'G2NR_SPRINT_LAND-{srcname}.MAN';dest=out/f'{overlay}-{name}.MAN';a=load_man(src)
 data=[]
 for k,d in chunks(src.read_bytes()):
  if k==0xa020:
   assert d[2:].startswith(ln(srcname));d=d[:2]+ln(name)+d[2+len(ln(srcname)):]
  if k==0xa010:d=d.replace(srcname.encode(),name.encode()).replace(b'G2NR_SPRINT_LAND.ASC',overlay.encode()+b'.ASC')
  data.append(chunk(k,d))
 dest.write_bytes(b''.join(data));b=load_man(dest);assert b['name']==name and b['next']==nextname and b['frames']==49 and b['data'][0xa090]==a['data'][0xa090] and a['bbox']==b['bbox']
 msb=b''
 for k,d in base[:5]:
  if k==0xf100:d=d.replace(b'G2NR_SPRINT_LAND.MDS',overlay.encode()+b'.MDS')
  msb+=chunk(k,d)
 msb+=chunk(0xf520,ln(name)+struct.pack('<I',1)+ln(nextname)+struct.pack('<2f',.05,.12)+ln('M.')+ln(overlay+'.ASC')+ln('F')+struct.pack('<II3f',0,48,50.,0.,1.))
 msb+=chunk(0xf5a0,struct.pack('<I',2))
 for frame in (3,16):msb+=chunk(0xf5a2,struct.pack('<I',frame)+ln('RUN')+struct.pack('<2f',1000.,1.))
 msb+=chunk(0xf5af,b'')+b''.join(chunk(k,d) for k,d in base[-3:]);(out/f'{overlay}.MSB').write_bytes(msb);shutil.copyfile(old/'G2NR_SPRINT_LAND.MDH',out/f'{overlay}.MDH')
 onlynames=[d.split(b'\n')[0] for k,d in chunks(msb) if k in (0xf520,0xf530,0xf540)];assert onlynames==[b'T_FALLDN_2_RUNL'];print(overlay,'known ID only; approved V5 samples identical',len(b['data'][0xa090]))
