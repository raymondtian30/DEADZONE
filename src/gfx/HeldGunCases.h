#pragma once

// C06/C07: named states of the gun in hand, one list per weapon family, built the way GameViewmodel.cpp builds and
// poses them (viewmodelParams / viewmodelPose). Shared by the Metal check (--gun-check) and the headless suite.

#include "core/Attachments.h"
#include "core/Balance.h"
#include "core/Weapons.h"
#include "gfx/GunModels.h"

#include <string>
#include <vector>

namespace heldgun {

struct Case {
    std::string name;
    gunmodel::Params params;
    m3::Xform xf;
    bool partsMove = false;   // the state rebuilds moving parts: its mesh must differ from the family's hip build
};

inline m3::Xform pose(const gunmodel::Pose& p, const gunmodel::ReloadTilt& tilt = {}) {
    return gunmodel::tiltedPose(p.pitch, p.yaw, 0, p.pos, tilt);
}

struct Family {
    const char* block;   // the plan block (OGRE-PLAN.md)
    const char* name;
    int weapon;
};

inline const std::vector<Family>& families() {
    static const std::vector<Family> f{
        {"C07a", "carbine", loadout::M4},     {"C07b", "ak", loadout::AK},
        {"C07c", "smg", loadout::SMG},        {"C07d", "shotgun", loadout::SHOTGUN},
        {"C07e", "sniper", loadout::SNIPER},  {"C07f", "lmg", loadout::LMG},
        {"C07g", "pistol", loadout::M9},      {"C07h", "revolver", loadout::REVOLVER},
        {"C07i", "machine-pistol", loadout::MACHINE_PISTOL},
    };
    return f;
}

inline std::vector<Case> cases(const Family& fam) {
    const int w = fam.weapon;
    const std::string n = std::string(fam.name) + "-";
    const loadout::WeaponDef& wd = loadout::def(w);
    const loadout::GunStyle style = wd.style;
    const bool pistolLike = style == loadout::GunStyle::Pistol || style == loadout::GunStyle::MachinePistol;
    const bool revolver = style == loadout::GunStyle::Revolver;
    const bool pump = loadout::traits(w).action == loadout::Action::Pump;
    const bool bolt = loadout::traits(w).action == loadout::Action::Bolt;
    const bool tube = gunmodel::specMagKind(w) == 5;   // loaded shell by shell

    std::vector<Case> out;
    gunmodel::Params p;
    p.weapon = w;
    const gunmodel::Result gun = gunmodel::build(p);
    const gunmodel::Pose hip = gunmodel::hipPose(w);
    out.push_back({n + "hip", p, pose(hip)});
    gunmodel::Params aimed = p;
    aimed.aimed = true;
    aimed.supportBehind = true;
    aimed.aimedScope = wd.scoped;
    out.push_back({n + "ads", aimed, pose(gunmodel::adsPose(w, gun)), wd.scoped});

    // Reload: a magazine change, or shell by shell (pump shotgun, revolver).
    if (tube || revolver) {
        gunmodel::Params r = p;
        const loadout::ShellPlan sp = revolver ? loadout::revolverPlan(wd.reloadTime, 0, wd.magSize, 99)
                                               : loadout::shellPlan(wd.reloadTime, 0, wd.magSize, 99);
        const double tot = sp.total();
        r.shells = sp.shells;
        r.shellFrom = sp.start / tot;
        r.shellTo = sp.shellsDone() / tot;
        r.shellBack = (sp.racks ? sp.rack * 0.4 : sp.end * 0.6) / tot;
        r.reload = (sp.start + sp.each * 1.5) / tot;   // the second round going in
        out.push_back({n + "reload-shells", r, pose(hip, gunmodel::reloadTilt(w, 1.0)), true});
        if (pump && sp.racks) {
            r.reload = (sp.shellsDone() + sp.rack * 0.7) / tot;
            r.pump = 11.0;   // the forend racked to chamber
            out.push_back({n + "reload-rack", r, pose(hip, gunmodel::reloadTilt(w, 0.6)), true});
        }
    } else {
        gunmodel::Params r = p;
        r.reload = 0.35;
        out.push_back({n + "reload-mag-out", r, pose(hip, gunmodel::reloadTilt(w, 1.0)), true});
        r.reload = 0.92;
        const double rack = gunmodel::reloadRack(r.reload);
        if (bolt) r.boltLift = std::min(1.0, rack * 4.0);
        if (pistolLike) r.slide = rack * 3.2;
        out.push_back({n + "reload-rack", r, pose(hip, gunmodel::reloadTilt(w, 0.4)), true});
    }
    if (!tube) {   // the ammo check (a tube cannot be pulled: only tipped toward you)
        gunmodel::Params r = p;
        r.reload = 0.30;
        r.checkRounds = wd.magSize / 2;
        r.checkCap = wd.magSize;
        out.push_back({n + "ammo-check", r, pose(hip, gunmodel::reloadTilt(w, 0.85)), true});
    }
    out.push_back({n + "inspect-left", p, pose(hip, gunmodel::inspectTilt(w, 0.3))});
    out.push_back({n + "inspect-right", p, pose(hip, gunmodel::inspectTilt(w, 0.7))});

    {   // Recoil at its cap, trigger back, and the family's moving part at its travel.
        gunmodel::Params r = p;
        r.triggerPull = 1;
        if (pistolLike) r.slide = 3.2;
        if (revolver) {
            r.hammer = 1;
            r.cylinderTurn = 1.0 / 3.0 * 3.141592653589793;
        }
        if (pump) r.pump = 11.0;
        const double recoil = 22;
        gunmodel::Pose k = hip;
        k.pos.z -= recoil * 0.0036;
        k.pos.y += recoil * 0.0008;
        k.pitch += recoil * 0.0048;
        out.push_back({n + "recoil", r, pose(k), true});
    }
    if (bolt) {   // the bolt cycled after a shot: handle up and drawn back
        gunmodel::Params r = p;
        r.boltLift = 1;
        r.boltBack = bal::BOLT_TRAVEL;
        out.push_back({n + "bolt-back", r, pose(hip), true});
    }

    {   // Attachment combinations: a sight, a muzzle device, an under-rail part and a laser from the hip; then a
        // second kit aimed. Parts the gun cannot take are ignored by the model, so each family gets a kit it fits.
        gunmodel::Params a = p;
        a.fit.id[attach::OPTIC] = pistolLike || revolver ? attach::RED_DOT : wd.scoped ? attach::SCOPE8 : attach::RED_DOT;
        a.fit.id[attach::MUZZLE] = attach::SUPPRESSOR;
        a.suppressor = true;
        a.fit.id[attach::LASER] = attach::LASER_GREEN;
        if (!pistolLike && !revolver) a.fit.id[attach::GRIP] = style == loadout::GunStyle::Lmg ? attach::BIPOD : attach::VERTICAL_GRIP;
        out.push_back({n + "kit-a", a, pose(hip), true});
        gunmodel::Params b = p;
        b.fit.id[attach::OPTIC] = pistolLike || revolver ? attach::RED_DOT : wd.scoped ? attach::SCOPE4 : attach::HOLO;
        b.fit.id[attach::LIGHT] = attach::FLASHLIGHT;
        b.fit.id[attach::MUZZLE] = pistolLike || revolver ? attach::NONE : attach::COMPENSATOR;
        if (!pistolLike && !revolver) b.fit.id[attach::GRIP] = attach::ANGLED_GRIP;
        b.fit.id[attach::MAG] = attach::EXTENDED_MAG;
        b.aimed = true;
        b.supportBehind = true;
        b.aimedScope = wd.scoped || b.fit.id[attach::OPTIC] == attach::SCOPE4;
        out.push_back({n + "kit-b-ads", b, pose(gunmodel::adsPose(w, gunmodel::build(b))), true});
    }
    if (w == loadout::M4) {   // C06b: sight glass and lit reticles aimed, and camouflage skins
        for (int optic : {attach::RED_DOT, attach::HOLO}) {
            gunmodel::Params g = p;
            g.fit.id[attach::OPTIC] = optic;
            g.aimed = true;
            g.supportBehind = true;
            out.push_back({n + (optic == attach::RED_DOT ? "reddot-ads" : "holo-ads"), g,
                           pose(gunmodel::adsPose(w, gunmodel::build(g))), false});   // (the M4 comes with a red dot)
        }
        // The built-in sights (FPS_MODELS=off) are the ones with see-through glass panes.
        for (int optic : {attach::RED_DOT, attach::HOLO}) {
            gunmodel::Params g = p;
            g.fileAttachments = g.fileModels = false;
            g.fit.id[attach::OPTIC] = optic;
            g.aimed = true;
            g.supportBehind = true;
            out.push_back({n + (optic == attach::RED_DOT ? "builtin-reddot-ads" : "builtin-holo-ads"), g,
                           pose(gunmodel::adsPose(w, gunmodel::build(g))), true});
        }
        gunmodel::Params c = p;   // camouflage on the parts that take it: the muzzle device and the grip
        c.fit.id[attach::MUZZLE] = attach::SUPPRESSOR;
        c.suppressor = true;
        c.fit.skin[attach::MUZZLE] = 2;   // woodland
        c.fit.id[attach::GRIP] = attach::VERTICAL_GRIP;
        c.fit.skin[attach::GRIP] = 4;     // urban
        out.push_back({n + "skins-camo", c, pose(hip), true});
        gunmodel::Params all = c;   // every slot camouflaged, with a part fitted wherever one goes
        all.fit.id[attach::OPTIC] = attach::ACOG;
        all.fit.id[attach::MAG] = attach::EXTENDED_MAG;
        all.fit.id[attach::LASER] = attach::LASER_GREEN;
        all.fit.id[attach::LIGHT] = attach::FLASHLIGHT;
        all.fit.id[attach::MAGNIFIER] = attach::NONE;
        for (int slot = 0; slot < attach::SLOT_COUNT; ++slot) all.fit.skin[slot] = 2 + slot % 4;
        out.push_back({n + "skins-all-camo", all, pose(hip), true});
    }
    return out;
}

} // namespace heldgun
