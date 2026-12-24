# G2NRSprint 0.3.1 (animation-only fallback)

Y toggles sprint for unarmed, readied magic and forward surface swimming. Based on in-game feedback, 0.3.1 retains the exact original S_SWIMF motion samples and native sound events, increasing its animation rate from 25 to 35 FPS. The tested 0.3.0 DLL and land/magic clips are byte-identical. Native idle, backwards swimming, diving, drowning, climbing, casting and other weapon animations are not modified.

`sprint/tools/retime_native_swim.py` takes locally owned Gothic II animation inputs and the 0.3.0 overlay directory, then produces the retimed output without redistributing the base game files in the repository. The code-only CI artifact requires the separately generated animation overlay to be installable.
