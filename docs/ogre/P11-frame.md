# Production UI on Metal

Run `make ogre` with the P02 environment. Launch `build/fpsgame-ogre` and select a map with the pointer or arrows, then press Enter to deploy. SDL logical coordinates map into the same 1200 × 800 space used by the Metal Canvas. Game owns the profile, selected loadout, simulation and HUD. OGRE supplies the world placeholder clear.

The following captures use a fixed seed and isolated profile. The HUD capture uses the classic setting and advances two seconds through the spawn fade.

```sh
build/fpsgame-ogre --screenshot build/p11-menu.png --menu
build/fpsgame-ogre --hud build/p11-hud.png
```

Both 2400 × 1600 Metal exports were inspected. The first showed the map cards and deployment controls. The second showed the clear behind the compass, minimap, ammunition and crosshair. Enter deployed in the running SDL window and Escape returned to the menu during P11 verification.
