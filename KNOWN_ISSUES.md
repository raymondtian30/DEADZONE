# KNOWN ISSUES

Tracked as GitHub issues: https://github.com/raymondtian30/DEADZONE/issues

- Display settings (#86) still need on-display verification of mode changes, HiDPI layout and menu hit targets.
- [#23](https://github.com/raymondtian30/DEADZONE/issues/23) needs in-game review of the ammo-check poses and handgun witness holes, the flat rig, wrist compass and GPS. The M24 bolt-open inspection pose remains open. NVG brightness still reacts per frame, and GPU appearance and persistence need display verification and owner sign-off (#240).
- Surrendered soldiers: the kneeling hands-up pose is set on both soldier renderers but has not been seen on screen (GPU skinned path unverified); no dropped-rifle prop; he never gets up again if the player walks away; no rally-point or stage-section fallback (retreat goes to a mate or directly away); gunners and snipers never retreat.
- Barricaded doors: soldier pathfinding treats a barricade like any closed door (no extra cost), so a patrol or search may route through a roughly 6 second hack instead of around it.
