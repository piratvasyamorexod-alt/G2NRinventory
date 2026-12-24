# G2NRSprint 0.3.2

Fix surface swim-to-dive transition: the land and spell overlay no longer contains any swim animation. The native player S_SWIMF clip is accelerated using the model-local time scale only during the engine animation update while Y sprint is enabled and normal forward surface swimming is active. Native transition IDs, diving and idle remain intact. Entry/exit/dive blends are explicitly excluded. Prior time scale is restored immediately; no shared prototype or global timing changes.
