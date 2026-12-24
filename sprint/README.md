# G2NRSprint 0.1.0
Standalone Gothic II: Night of the Raven / Union plugin. Physical Y toggles a
locomotion overlay; the base walking or potion animations are not modified.
The plugin only applies the overlay to a compatible 34-node hero skeleton
(checksum c63488c2), in normal unarmed ground locomotion. Weapons, held objects,
water, climbing, cutscenes, menus, inventory and a competing run override
temporarily suspend it. Loading a save or changing the world resets it.
The overlay is removed before saving so the save does not depend on the plugin.
The native code CI build is intentionally separate from assembling the compiled
animation overlay with the authorized common rig. The code-only CI VDF is not
the complete installable deliverable.
