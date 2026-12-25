G2NRSprint 0.4.1 – animation lifetime fix

A live crash dump identified the destructed 26-frame right-foot brake T_RUNR_2_RUN precisely by its retained six-float bounding box: its name and sample matrix were destroyed while the engine still advanced frame 25. Retain the current compatible root and each exact owned prototype once for process lifetime (bounded to one root and six names). No new IDs, no raw active-channel access, no changes to animation files. Delay ordinary removal during active braking, landing or wading, avoid cycling overlays on transient UI/focus and pose changes, prevent landing-only overlay mutation during active own locomotion. Native save/world resets still remove the model overlays; retained references prevent stale history pointers and keep the base alive. Unknown root identity/overlay mismatch fail closed. Windows CI and live retest needed.

G2NRSprint 0.4.0 – natural waterwalk V5

The approved 34-frame, 50 fps forward-waterwalk loop travels 158.4cm in .66s. The independent G2NR_SPRINT_WADE overlay reuses exactly S_WALKWL, T_WALK_2_WALKWL, T_WALKWL_2_WALK, with matching endpoints and native next animation names. Backwards alias and native swim, dive, strafe/turn transitions are untouched. It is applied once at a safe boundary per Y session, held through water/land, deferred removal until no active wade/swim/landing transitions; reset and save remove only owned overlays. Exact native shape/animation graph and no other waterwalk override required for replacement; on unsupported native clips the 0.3.9 player-only rate fallback remains, with no global changes. Original 0.3.8 sprint/brake/landing assets unchanged. Live test required.

G2NRSprint 0.3.9 – faster forward wading

Y-enabled forward waterwalk S_WALKWL (unarmed) runs at 1.65x native cycle rate. Retains normal animation, no additional model overlay or animation IDs. Native potion/other S_WALKWL overrides, direction changes, transitions, swimming/diving, and disabled sprint are excluded. The existing surface swim multiplier remains 1.4x; all 0.3.8 animation assets are unchanged. Windows build required, live test pending.

G2NRSprint 0.3.8 – natural sprint braking (asset-only)

Ordinary and magic modes now have two native foot-phase stop transitions, T_RUNL_2_RUN/T_RUNR_2_RUN and their MAG variants. 26 frames @ 50fps, half-second total, 67.46cm travel. The existing 0.3.7 DLLs, sprints and landings remain byte-identical. Use build_brake_assets.py after generating brake.py and brake_right.py, then assemble_brake_vdf.py with exact approved 0.3.7 VDF. All native animation IDs are known (including base F540 right-side aliases). Live test pending.

G2NRSprint 0.3.7 – ZModelProtoExtender compatibility

0.3.6 caused a live crash on Y during zCModelPrototype::Load in ZModelProtoExtender. Remove the two newly named animations entirely: both approved V5 clips now override only the existing base T_FALLDN_2_RUNL ID, using one mode-specific overlay at a time. The previously working 0.3.5 LAND overlay and sprint assets remain byte-identical. No global insertion of new animation IDs. Native fall damage and stand landing retained. Both mode variants carry exactly the previously approved encoded V5 samples. Live game test required.

G2NRSprint 0.3.6 – moving non-damaging short fall

Adds separate motion clips starting from the exact native S_FALLDN hold. When the game chooses T_FALLDN_2_STAND, the player is sprinting and forward is held, the hook substitutes the moving clip before calling the original LandAndStartAni. Without forward, or in damage/acrobatics/water/unsupported graphs, the original is used. Native damage/physics and ordinary jump unchanged. The new clip runs 0.96 s and accelerates from a short asymmetric ground absorption into the existing sprint. Live game test required.

G2NRSprint 0.3.5 – landing runtime correction

Standard and readied magic: two real grounded steps using CMU capture 127_25 and an upper-body balance trace from 104_13. The exact native S_JUMP hold pose is preserved at entry; output matches the existing sprint phase and ~520 cm/s at exit. First foot locked during impact, second foot locked during the catching step; stable knee plane fades in over 80 ms, smooth hip height and lateral weight shift, both RUN contact events. Native standing land, high/short fall, acrobatic overlays, water/dive, takeoff and damage logic are left intact. Windows CI validates code, actual GothicStarter playtest still required. Final transition 0.80 s; two supports followed by 0.16 s of flight before the next running contact.

0.3.5 fixes the inflated landing MAN envelopes: both clips use measured root-relative mesh bounds, min Y -96.666 instead of -125 cm, matching the existing run envelope. Native flight/floor/physics analysis identifies the envelope as a plausible contributor to the observed abrupt hop. Shorter incoming blend (0.05s) and longer outgoing (0.12s) preserve the identical 41-frame pose samples, sound events and movement. Log path is the game's executable directory with current-directory fallback; transition trace uses validated named-animation lookup only. No physics hooks, collision flags, takeoff, swim, dive or run assets are modified. Live confirmation is still required.

Build assets: put the user-authorized original MAN/MDH/MDM resources under animation/extracted following the prior source README (HUMANS.MDH, ARMOR_LEATHER_L.MDM, HUMANS-S_JUMP.MAN, HUMANS-S_FALLDN.MAN, HUMANS-T_RUNL_2_JUMP.MAN). Download the two original freely available CMU BVH recordings as animation/mocap/127_25.bvh and animation/mocap/104_13.bvh. For provenance see https://mocap.cs.cmu.edu and the MotionBuilder BVH release on https://codewelt.com/cmumocap/mb2. Run Python with NumPy and SciPy: python animation/build_mocap_assets.py. The 0.3.4 overlay assets are output in animation/mocap_assets; then run `python animation/fix_landing_runtime.py animation/mocap_assets animation/mocap_assets_035` and replace the old output with the corrected directory. Use the approved sprint-overlay-v10 assets unchanged with the 0.3.5 code VDF. Raw game/mocap inputs are not included.

The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217.
