# G2NRSprint 0.3.3

Adds separate optional standard and acrobatic landing transition overlays. Native jump, fall damage, ledge grabbing, standing landing and water transitions remain untouched. Detect the verified native animation graph and frame layout; unknown jump overrides retain their native behavior. Original running and spell sprint animations and scoped surface swim acceleration are unchanged. Landing overlays are only installed with the active Y sprint, and removed after a landing finishes. No raw active-channel reads.

Windows build creates the code VDF; the final package also contains the original approved sprint assets and generated landing overlays.
