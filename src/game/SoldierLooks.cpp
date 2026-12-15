#include "core/Cosmetics.h"
#include "game/Game.h"

// How soldiers are dressed: the player's look from the profile, and each enemy's from its type and variant.
// Plain data, used by both the software and the GPU soldier drawing.

using namespace cfg;

// How the player's profile dresses a soldier (third person and the character screen).
SoldierLook lookFromProfile(const Profile& p) {
    const cosmetics::UniformDef& u = cosmetics::uniform(p.uniform);
    SoldierLook look{u.uniform, u.uniformDark, u.pants, u.vest, u.helmet, u.gear, pal::Skin};
    look.helmetStyle = static_cast<int>(cosmetics::helmet(p.helmet).style);
    look.nvgType = p.nvg;
    look.skin = cosmetics::skinTone(p.skin);
    look.vest = cosmetics::vestStyleColor(p.vestStyle, u.vest);
    look.face = p.face;
    look.pack = p.pack;
    return look;
}

SoldierLook lookForEnemy(const Enemy& enemy) {
    static const SoldierLook kLooks[3] = {
        // Woodland, desert, urban.
        {RGBA(66, 84, 60), RGBA(42, 56, 40), RGBA(56, 66, 50), RGBA(72, 78, 56), RGBA(70, 78, 58),
         RGBA(30, 33, 28), pal::Skin},
        // Desert: lighter khaki uniform distinct from skin tone
        {RGBA(180, 155, 100), RGBA(130, 110, 75), RGBA(140, 120, 85), RGBA(130, 112, 78), RGBA(150, 130, 92),
         RGBA(58, 50, 40), RGBA(198, 150, 112)},
        {RGBA(76, 82, 96), RGBA(50, 54, 66), RGBA(58, 62, 74), RGBA(40, 44, 50), RGBA(46, 50, 56),
         RGBA(26, 28, 32), RGBA(170, 126, 96)},
    };
    SoldierLook look = kLooks[enemy.variant % 3];
    look.hostile = true;
    if (enemy.type == EnemyType::MachineGunner) {
        look.uniform = RGBA(58, 60, 54);
        look.uniformDark = RGBA(38, 40, 36);
        look.pants = RGBA(48, 50, 46);
        look.vest = RGBA(34, 36, 34);
        look.helmet = RGBA(44, 48, 42);
        look.helmetStyle = static_cast<int>(cosmetics::HelmetStyle::Heavy);
        look.pack = 0;
    } else if (enemy.type == EnemyType::Sniper) {
        look.uniform = RGBA(84, 98, 58);
        look.uniformDark = RGBA(58, 70, 40);
        look.pants = RGBA(74, 84, 52);
        look.vest = RGBA(92, 96, 64);
        look.helmet = RGBA(96, 104, 66);
        look.helmetStyle = static_cast<int>(cosmetics::HelmetStyle::Boonie);
        look.face = 4;
        look.pack = 3;
    } else if (enemy.type == EnemyType::Heavy) {
        // #855: plate carrier and heavy helmet, near black, so he reads as armoured at a glance.
        look.uniform = RGBA(52, 54, 56);
        look.uniformDark = RGBA(34, 36, 38);
        look.pants = RGBA(44, 46, 48);
        look.vest = RGBA(22, 24, 26);
        look.helmet = RGBA(30, 32, 34);
        look.helmetStyle = static_cast<int>(cosmetics::HelmetStyle::Heavy);
        look.pack = 0;
    }
    return look;
}
