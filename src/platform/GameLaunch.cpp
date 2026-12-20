#include "platform/GameLaunch.h"
#include "ui/Menus.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace platform {
bool GameLaunch::parse(int argc, const char* const* argv) {
    for (int i = 1; i < argc; i++) {
        const int optionIndex = i;
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            screenshotFrames = std::max(1, std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--layout") == 0 && i + 1 < argc) {
            options.layout = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            options.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--third-person") == 0) {
            thirdShot = true;
        } else if (std::strcmp(argv[i], "--primary") == 0 && i + 1 < argc) {
            primaryShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--secondary") == 0 && i + 1 < argc) {
            secondaryShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--utils") == 0 && i + 2 < argc) {
            utilA = std::atoi(argv[++i]);
            utilB = std::atoi(argv[++i]);
            if (utilA < 0 || utilA >= loadout::UTIL_COUNT || utilB < 0 || utilB >= loadout::UTIL_COUNT) {
                std::fprintf(stderr, "--utils expects two utility IDs from 0 to %d\n", loadout::UTIL_COUNT - 1);
                return false;
            }
        } else if (std::strcmp(argv[i], "--uniform") == 0 && i + 1 < argc) {
            uniformShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--helmet") == 0 && i + 1 < argc) {
            helmetShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--nvg") == 0 && i + 1 < argc) {
            nvgShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--gloves") == 0 && i + 1 < argc) {
            glovesShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--time") == 0 && i + 1 < argc) {
            timeShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--weather") == 0 && i + 1 < argc) {
            weatherShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
            tabShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--lens") == 0 && i + 1 < argc) {
            lensShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--classic-hud") == 0) {
            classicHudShot = true;
        } else if (std::strcmp(argv[i], "--nvg-on") == 0) {
            nvgOnShot = true;
        } else if (std::strcmp(argv[i], "--throw") == 0) {
            throwShot = true;
        } else if (std::strcmp(argv[i], "--center") == 0) {
            centerShot = true;
        } else if (std::strcmp(argv[i], "--shadow-splits") == 0 && i + 1 < argc) {
            shadowSplits = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--fixed-step") == 0) {
            fixedStep = true;
        } else if (std::strcmp(argv[i], "--perf") == 0) {
            perf = true;
        } else if (std::strcmp(argv[i], "--classic") == 0) {
            options.classicRenderer = true;
        } else if (std::strcmp(argv[i], "--weapon") == 0 && i + 1 < argc) {
            weaponShot = std::atoi(argv[++i]);
            if (weaponShot < 0 || weaponShot > 1) {
                std::fputs("--weapon expects slot 0 or 1\n", stderr);
                return false;
            }
        } else if (std::strcmp(argv[i], "--grenade") == 0) {
            grenadeShot = true;
        } else if (std::strcmp(argv[i], "--smoke") == 0 && i + 1 < argc) {
            smokeShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--free-roam") == 0) {
            options.freeRoam = true;
        } else if (std::strcmp(argv[i], "--unlock-all") == 0) {
            unlockAll = true;
        } else if (std::strcmp(argv[i], "--locked") == 0) {
            lockedShot = true;
        } else if (std::strcmp(argv[i], "--pause") == 0) {
            pauseShot = true;
        } else if (std::strcmp(argv[i], "--loading") == 0) {
            loadingShot = true;
            menuShot = true;
        } else if (std::strcmp(argv[i], "--debrief") == 0) {
            debriefShot = 1;
        } else if (std::strcmp(argv[i], "--debrief-dead") == 0) {
            debriefShot = 0;
        } else if (std::strcmp(argv[i], "--menu") == 0) {
            menuShot = true;
        } else if (std::strcmp(argv[i], "--attach") == 0 && i + 7 < argc) {
            attachWeapon = std::atoi(argv[++i]);
            for (int s = 0; s < 6; s++) {   // optic, muzzle, grip, mag, laser, rails (the flashlight slot is not on the command line)
                attachIds[s] = std::atoi(argv[++i]);
            }
        } else if (std::strcmp(argv[i], "--skin") == 0 && i + 1 < argc) {
            skinShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--mount") == 0 && i + 3 < argc) {
            for (int& v : mountShot) {
                v = std::atoi(argv[++i]);
            }
        } else if (std::strcmp(argv[i], "--money") == 0 && i + 1 < argc) {
            moneyShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--pos") == 0 && i + 2 < argc) {
            posX = std::atof(argv[++i]);
            posY = std::atof(argv[++i]);
            hasPos = true;
        } else if (std::strcmp(argv[i], "--outside") == 0) {
            outsideShot = true;
        } else if (std::strcmp(argv[i], "--car") == 0) {
            carShot = true;
        } else if (std::strcmp(argv[i], "--truck") == 0) {
            truckShot = true;
        } else if (std::strcmp(argv[i], "--stairs") == 0) {
            stairsShot = 1;
        } else if (std::strcmp(argv[i], "--compass") == 0) {
            compassShot = true;
        } else if (std::strcmp(argv[i], "--gps") == 0) {
            gpsShot = true;
        } else if (std::strcmp(argv[i], "--floor") == 0) {
            stairsShot = 2;
        } else if (std::strcmp(argv[i], "--below") == 0) {
            stairsShot = 3;
        } else if (std::strcmp(argv[i], "--rail-menu") == 0 && i + 1 < argc) {
            railMenuShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--holster") == 0) {
            holsterShot = true;
        } else if (std::strcmp(argv[i], "--orbit") == 0 && i + 1 < argc) {
            orbitShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--reload") == 0 && i + 1 < argc) {
            reloadShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--melee-ready") == 0) {
            meleeReady = true;
        } else if (std::strcmp(argv[i], "--pack") == 0) {
            packShot = true;
        } else if (std::strcmp(argv[i], "--inspect") == 0 && i + 1 < argc) {
            inspectShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--melee") == 0 && i + 1 < argc) {
            meleeShot = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--darken") == 0) {
            darkenShot = true;
        } else if (std::strcmp(argv[i], "--shatter") == 0) {
            shatterShot = true;
        } else if (std::strcmp(argv[i], "--aim") == 0) {
            aimShot = true;
        } else if (std::strcmp(argv[i], "--fire") == 0) {
            fireShot = true;
        } else if (std::strcmp(argv[i], "--settings") == 0) {
            settingsShot = true;
        } else if (std::strcmp(argv[i], "--frame-enemy") == 0) {
            frameEnemy = true;
        } else if (std::strcmp(argv[i], "--surrender") == 0) {
            surrenderShot = true;
        } else if (std::strcmp(argv[i], "--fit-suppressor") == 0) {
            fitSuppressor = true;
        } else if (std::strcmp(argv[i], "--kill") == 0) {
            killShot = true;
        } else if (std::strcmp(argv[i], "--flashbang") == 0) {
            flashbangShot = true;
        } else if (std::strcmp(argv[i], "--hurt") == 0 && i + 1 < argc) {
            hurtShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--blast") == 0) {
            blastShot = true;
        } else if (std::strcmp(argv[i], "--heli") == 0) {
            heliShot = true;
        } else if (std::strcmp(argv[i], "--crouch") == 0) {
            crouchShot = true;
        } else if (std::strcmp(argv[i], "--flashlight") == 0) {
            flashlightShot = true;
        } else if (std::strcmp(argv[i], "--sprint") == 0) {
            sprintShot = true;
        } else if (std::strcmp(argv[i], "--air") == 0 && i + 1 < argc) {
            airShot = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--pitch") == 0 && i + 1 < argc) {
            pitchShot = std::atof(argv[++i]);
            hasPitch = true;
        } else if (std::strcmp(argv[i], "--yaw") == 0 && i + 1 < argc) {
            yaw = std::atof(argv[++i]);
            hasYaw = true;
        } else {
            std::fprintf(stderr, "Unknown or incomplete game option: %s\n", argv[optionIndex]);
            return false;
        }
        for (int j = optionIndex + 1; j <= i; ++j) {
            if (std::strncmp(argv[j], "--", 2) == 0) {
                std::fprintf(stderr, "Missing argument to %s\n", argv[optionIndex]);
                return false;
            }
        }
    }
    if (primaryShot >= loadout::WEAPON_COUNT || secondaryShot >= loadout::WEAPON_COUNT ||
        attachWeapon >= loadout::WEAPON_COUNT || meleeShot >= loadout::MELEE_COUNT) {
        std::fputs("Weapon ID is outside the available loadout\n", stderr);
        return false;
    }
    const bool scripted = screenshotPath != nullptr;
    // Screenshot runs never touch the player's real save file.
    if (!scripted) {
        options.profilePath = defaultProfilePath();
        options.env = {-1, -1};   // a fresh sky every mission until the menu says otherwise
    }
    if (!scripted) options.settingsPath = settings::defaultSettingsPath();
    // Rank locks apply in real play; screenshot runs open everything (their flags pick any gear) unless --locked.
    options.locks = scripted ? lockedShot : !unlockAll;
    options.profileReadOnly = !scripted && unlockAll;
    options.hints = !scripted;   // first-run tips: real play only (#94)
    if (timeShot > -2) options.env.time = timeShot;
    if (weatherShot > -2) options.env.weather = weatherShot;
    return true;
}

Screen GameLaunch::initialScreen() const {
    if (packShot) return Screen::Inventory;
    if (debriefShot >= 0) return Screen::Debrief;
    if (pauseShot) return Screen::Paused;
    if (settingsShot) return Screen::Settings;
    return screenshotPath && !menuShot ? Screen::Playing : Screen::Menu;
}

void GameLaunch::prepare(Game& game, MainMenu& mainMenu, inv::Bag& bag) const {
    mainMenu.openTab(tabShot);
    if (screenshotPath && menuShot) mainMenu.previewMap(options.layout, options.env);
    if (railMenuShot >= 0) {
        mainMenu.previewRailMenu(attachWeapon >= 0 ? attachWeapon : 0, railMenuShot);
    }
    {
        // Screenshot-only overrides: loadout and cosmetics.
        loadout::Loadout kit = game.currentLoadout();
        if (primaryShot >= 0) kit.primary = primaryShot;
        if (secondaryShot >= 0) kit.secondary = secondaryShot;
        if (utilA >= 0 && utilB >= 0) {
            for (int& u : kit.utils) u = 0;
            kit.utils[utilA] = loadout::utilDef(utilA).count;
            kit.utils[utilB] = loadout::utilDef(utilB).count;
        }
        if (primaryShot >= 0 || secondaryShot >= 0 || utilA >= 0) {
            game.setLoadout(kit);
            game.newLevel(options.layout);
        }
        Profile& pr = game.profile();
        // Gear and money flags are for captures only: in real play they would skip the rank locks and ownership.
        if (screenshotPath) {
            if (uniformShot >= 0) pr.uniform = uniformShot;
            if (helmetShot >= 0) pr.helmet = helmetShot;
            if (nvgShot >= 0) pr.nvg = nvgShot;
            if (glovesShot >= 0) pr.gloves = glovesShot;
            if (moneyShot >= 0) pr.money = moneyShot;
            if (fitSuppressor) {
                // Screw a can onto the gun in hand and redeploy with it.
                const int gun = game.currentLoadout().primary;
                if (attach::fits(gun, attach::SUPPRESSOR)) {
                    pr.attOwned |= uint64_t{1} << attach::SUPPRESSOR;
                    pr.fit[gun][attach::MUZZLE] = attach::SUPPRESSOR;
                    game.newLevel(options.layout);
                }
            }
            if (flashlightShot) {
                // A flashlight on the gun in hand, switched on (set after the level is built, below).
                const int gun = game.currentLoadout().primary;
                if (attach::fits(gun, attach::FLASHLIGHT)) {
                    pr.attOwned |= uint64_t{1} << attach::FLASHLIGHT;
                    pr.fit[gun][attach::LIGHT] = attach::FLASHLIGHT;
                    pr.fit[gun].clampMounts(gun);
                    game.newLevel(options.layout);
                }
            }
            if (attachWeapon >= 0 && attachWeapon < loadout::WEAPON_COUNT) {
                for (int id : attachIds) {
                    if (attach::fits(attachWeapon, id)) {
                        pr.attOwned |= uint64_t{1} << id;
                        pr.fit[attachWeapon][attach::def(id).slot] = id;
                    }
                }
                attach::Fit& f = pr.fit[attachWeapon];
                for (int sl = 0; sl < attach::SLOT_COUNT; sl++) {
                    f.skin[sl] = f[sl] != attach::NONE ? skinShot : 0;
                }
                f.opticSlide = mountShot[0];
                f.laserSlide = mountShot[1];
                f.laserSide = mountShot[2];
                f.clampMounts(attachWeapon);
                game.newLevel(options.layout);   // pick the parts up
            }
        }
        if (lensShot >= 0 || classicHudShot) {
            settings::Settings s = game.settings();
            if (lensShot >= 0) {
                s.lens = lensShot;
            }
            if (classicHudShot) {
                s.hud = settings::HUD_CLASSIC;
            }
            s.clamp();
            game.setSettings(s);
        }
    }
    if (meleeShot >= 0) {
        loadout::Loadout kit = game.currentLoadout();
        kit.melee = meleeShot;
        game.setLoadout(kit);
        game.newLevel(options.layout);
        game.skipFade();
        game.meleeKey();   // start swinging: pick the frame with --frames
    }
    if (reloadShot >= 0) {
        game.skipFade();
        game.startReloadAt(reloadShot);   // with --frames 2 the frame shows this moment of the reload
    }
    if (meleeReady) {
        game.skipFade();
        game.equipMeleeKey();   // key 3: the melee weapon out and ready (screenshots)
    }
    if (inspectShot >= 0) {
        game.skipFade();
        game.inspectAt(inspectShot);   // freeze-frame the H inspection at this fraction (with --frames 2)
    }
    if (nvgOnShot) game.toggleNvg();
    if (frameEnemy) {
        game.frameNearestEnemy();
    }
    if (surrenderShot) {
        game.surrenderForShot();
    }
    if (compassShot || gpsShot) {
        game.raiseNavigationForShot(compassShot, gpsShot);
    }
    if (stairsShot > 0) {
        game.standByStairs(stairsShot >= 2);
        if (stairsShot == 3 && !game.standSoldierBelow()) {
            std::fprintf(stderr, "--below: no flight down from here with a soldier below\n");
        }
    }
    if (outsideShot) {
        game.standOutsideStoreyBuilding();
    }
    if (carShot) {
        game.standByTraffic();
    }
    if (truckShot) {
        game.standByFieldTruck();
    }
    if (shatterShot) {
        game.shatterEveryOtherPane();
    }
    if (centerShot) {
        game.moveToCenter();
    }
    if (darkenShot) {
        game.breakEveryOtherLight();
    }
    if (hasPos) {
        game.moveTo(posX, posY);
    }
    if (killShot) {
        game.killNearestForShot();
    }
    if (hurtShot > 0) {
        game.hurtForShot(hurtShot);
    }
    if (flashbangShot) {
        game.flashbangForShot();
    }
    if (blastShot) {
        game.demoBlast();
    }
    if (heliShot) {
        game.heliForShot();
    }
    if (crouchShot) {
        game.setCrouchForShot(1.0);
    }
    if (flashlightShot) {
        game.setFlashlightForShot();
    }
    if (sprintShot) {
        game.setSprintForShot();
    }
    if (hasPitch) {
        game.setPitchForShot(pitchShot);
    }
    if (hasYaw) {
        game.setYaw(yaw);
    }
    if (weaponShot != 0) {
        game.selectWeapon(weaponShot);
    }
    if (throwShot) {
        game.skipFade();
        game.throwUtility();
    }
    if (holsterShot) {
        game.toggleHolster();
    }
    if (thirdShot) {
        game.toggleCamera();
        game.setOrbit(orbitShot);
    }
    if (grenadeShot) {
        game.dropDemoGrenade();
    }
    if (smokeShot >= 0) {
        game.dropDemoSmoke(smokeShot);
    }
    if (packShot) {
        bag = game.backpackBag();
        bag.util[loadout::UTIL_FLASH] += 3;   // a few spare ones to show
        bag.util[loadout::UTIL_DECOY] += 2;
    }
    if (debriefShot >= 0) {
        game.demoDebriefForShot(debriefShot == 1);   // last: a mission's worth of numbers, then the end
    }
    if (pauseShot || packShot) {
        game.skipFade();   // Both overlays freeze the background before the first gameplay update.
    }
}

void GameLaunch::frameInput(Game& game, int frame) const {
    if (aimShot || fireShot) {
        InputState aim;
        aim.aimHeld = aimShot;
        aim.fireHeld = fireShot && frame >= screenshotFrames - 3;
        game.setInput(aim);
    }
    if (airShot >= 0) {
        game.setAirForShot(airShot);
    }
}

void menuSelectionChanged(Game& game, int layout, const env::Setting& sky, const loadout::Loadout& kit,
                          BackdropPreview& preview, MenuLoad& pending) {
    game.setLoadout(kit);
    if (layout != game.chosenLayout()) {
        preview.mapChanged();   // rebuilt once browsing stops
        return;
    }
    preview.cancel();   // back on the map already shown (or a sky pill): nothing to rebuild
    if (!game.sameEnvironment(sky)) {
        pending = MenuLoad::Relight;   // same map, new sky: relit (shading follows the sun), not regenerated
    }
}

bool menuPlay(Game& game, int layout, const env::Setting& sky, const loadout::Loadout& kit, BackdropPreview& preview,
              MenuLoad& pending) {
    if (!preview.pending() && pending == MenuLoad::None && game.levelReusable(layout, sky)) {
        game.startRoundOnThisLevel(kit);   // the level on screen is the one played
        return true;
    }
    preview.cancel();
    pending = MenuLoad::Play;
    return false;
}

bool runMenuLoad(Game& game, int layout, const env::Setting& sky, const loadout::Loadout& kit, MenuLoad& pending) {
    const MenuLoad what = pending;
    pending = MenuLoad::None;
    if (what == MenuLoad::Relight) {
        game.changeEnvironment(sky);
        return false;
    }
    if (what == MenuLoad::Backdrop || what == MenuLoad::Play) {
        game.setLoadout(kit);
        game.setEnvChoice(sky);
        game.newLevel(layout);
    }
    return what == MenuLoad::Play;
}
} // namespace platform
