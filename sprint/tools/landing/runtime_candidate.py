from retarget_mocap import *
from contact_refine_v2 import fix_contact
if __name__=='__main__':
 _,jump=decode(src/'HUMANS-S_JUMP.MAN');_,flight=decode(src/'HUMANS-T_RUNL_2_JUMP.MAN')
 for mode in ['', 'MAG']:
  _,run=decode(old/f'G2NR_SPRINT-S_{mode}RUNL.MAN');raw=transition(run,jump,selected='balanced',magic=mode=='MAG',runtime=True);seq=fix_contact(raw,run)
  np.savez(out/f'MOCAP_runtime_{mode or "BASE"}.npz',jump=flight,land=seq,run=run)
