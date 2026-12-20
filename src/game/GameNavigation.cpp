// Navigation without a minimap or compass strip (realistic UI system 5): a compass on the left wrist (K) that
// you raise to read, its card swinging and settling, luminous marks at night; and a handheld GPS (M, with the
// REALISTIC HUD) held up in front of you, the gun lowered, its screen showing the map around you, north up,
// your position, the gates and the extraction point, and the objective on its top line. It knows nothing of
// where the enemy is. The compass and GPS are drawn in GameNavigationRender.cpp.
#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

void Game::toggleCompass() {
    if (player.health <= 0) {
        return;
    }
    compassUp = !compassUp;
}

void Game::raiseNavigationForShot(bool compass, bool gps) {
    if (compass) {
        compassUp = true;
        compassRaise = 1;
    }
    if (gps) {
        showBigMap = true;
        gpsRaise = 1;
    }
}

void Game::updateNavigation(double dt) {
    const bool alive = player.health > 0;
    if (!alive) {
        ammoCheckT = -1;   // (updateGame stops before the check's own update once you are down)
    }
    const bool gpsWanted = showBigMap && !settings_.classicHud() && alive;
    // Using the gun puts both away.
    if (input.fireHeld || input.spaceHeld || input.aimHeld || aimLatched || player.reloading || throwT > 0
        || player.meleeT > 0 || !alive) {
        compassUp = false;
        if (!settings_.classicHud()) {
            showBigMap = false;
        }
    }
    auto approach = [dt](double v, bool up, double rate) { return std::max(0.0, std::min(1.0, v + (up ? dt : -dt) * rate)); };
    compassRaise = approach(compassRaise, compassUp && alive, 3.5);
    gpsRaise = approach(gpsRaise, gpsWanted, 3.0);

    // The card is a damped spring toward magnetic north under you (the view's heading): it overshoots a fast turn
    // and settles in about a second.
    const double heading = normAng(player.angle + kPi / 2);   // 0 facing north (up the map), +90 degrees east
    const double err = normAng(heading - needle);
    needleVel += (err * 38.0 - needleVel * 7.5) * dt;
    needle = normAng(needle + needleVel * dt);
}

