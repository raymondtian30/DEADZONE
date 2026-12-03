#pragma once

#include "game/Game.h"

// Edge-triggered actions. (ESC opens the pause menu: see main.)
template<class Pressed>
void handleActionKeys(Game& game, Pressed pressed, bool fireReleased) {
    using namespace settings;
    if (pressed(ACT_FIRE_ALT)) game.pressSpaceTrigger();
    if (pressed(ACT_RELOAD)) game.startReload();
    if (pressed(ACT_MELEE)) game.equipMeleeKey();
    if (pressed(ACT_MEDKIT)) game.medkitKey();
    if (pressed(ACT_LOAD_MAGS)) game.loadMagazines();
    if (pressed(ACT_JUMP)) game.jump();
    if (pressed(ACT_LASER)) game.toggleLaser();
    if (pressed(ACT_FLASHLIGHT)) game.toggleFlashlight();
    if (pressed(ACT_HOLSTER)) game.toggleHolster();
    if (pressed(ACT_BIG_MAP)) game.toggleBigMap();
    if (pressed(ACT_FIRE_MODE)) game.cycleFireMode();
    if (pressed(ACT_PRIMARY)) game.selectKey(0);
    if (pressed(ACT_SECONDARY)) game.selectKey(1);
    if (pressed(ACT_UTIL1)) game.utilityKey(1);
    if (pressed(ACT_UTIL2)) game.utilityKey(-1);
    if (pressed(ACT_CAMERA)) game.toggleCamera();
    if (pressed(ACT_KICK)) game.kickDoor();
    if (pressed(ACT_NVG)) game.toggleNvg();
    if (pressed(ACT_AIM_TOGGLE)) game.toggleAim();
    if (pressed(ACT_INSPECT)) game.inspectGun();
    if (pressed(ACT_CHECK_AMMO)) game.checkAmmo();
    if (pressed(ACT_RADIO)) game.radioKey();
    if (pressed(ACT_COMPASS)) game.toggleCompass();
    if (pressed(ACT_NEXT_WEAPON)) game.cycleWeapon(1);
    if (pressed(ACT_PREV_WEAPON)) game.cycleWeapon(-1);
    if (pressed(ACT_MAGNIFIER)) game.toggleMagnifier();   // flips a fitted magnifier in or out while aiming
    // ACT_MIRROR is held, not edge-triggered: see InputState::mirror.
    if (pressed(ACT_SHOUT)) game.shoutKey();
    if (pressed(ACT_INTERACT)) game.interactKey();
    if (pressed(ACT_FIRE)) game.pressTrigger();
    if (fireReleased) game.releaseTrigger();
}
