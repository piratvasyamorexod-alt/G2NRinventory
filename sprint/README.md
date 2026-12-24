# G2NRSprint 0.1.2

Emergency package: the verified 0.1.0 native DLL is restored byte-for-byte, and the 0.1.1 animation assets are retained locally. A crash in 0.1.1's per-frame diagnostic occurred at the read of zCModelAniActive::protoAni after iterating all six channel slots without a valid-active count. The rollback removes that diagnostic entirely. Y toggles unarmed sprint. The code-only CI artifact is not the complete installable package; local assembly adds the approved animation overlay.
