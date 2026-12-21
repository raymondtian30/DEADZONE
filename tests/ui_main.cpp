#include "GameTest.h"
#include "TestRunner.h"
#include "ui/Menus.h"
#include "ui/InventoryScreen.h"
#include "core/Gamepad.h"
#include "platform/GameLaunch.h"
#include "core/GameVersion.h"
#include "core/SmithStats.h"
#include <cctype>
#include <fstream>

// The game shows its name and the README's version (#72), not a placeholder.
TEST(the_game_shows_its_name_and_the_readme_version) {
    CHECK(std::string(gameinfo::kName) == "DEADZONE");
    std::ifstream readme("README.md");
    std::string line, version;
    while (std::getline(readme, line)) {
        if (line.rfind("version ", 0) == 0) version = line.substr(8);
    }
    CHECK(!version.empty());
    CHECK_MSG(version == gameinfo::kVersion, "README %s, built %s", version.c_str(), gameinfo::kVersion);
}

// Key hints read the bindings (#63): short mouse names for the briefing table, full names elsewhere.
TEST(key_hint_names_follow_the_bindings) {
    CHECK(keyShort(settings::kMouseBase + 0) == "LMB" && keyShort(settings::kMouseBase + 1) == "RMB");
    CHECK(keyShort(settings::kMouseBase + 2) == "MMB" && keyShort(settings::kMouseBase + 4) == "MOUSE 5");
    CHECK(keyShort('M') == "M" && keyShort(settings::kKeyNone) == "UNBOUND");
    settings::Settings s;
    CHECK(keyName(s.keys[settings::ACT_MEDKIT]) == "5");   // the old hint said K (now the wrist compass)
    CHECK(keyName(s.keys[settings::ACT_NVG]) == "N");      // the old hint said B (now the aim toggle)
    CHECK(keyName(s.keys[settings::ACT_MELEE]) == "3");
    s.rebind(settings::ACT_MEDKIT, 'K');
    CHECK(keyName(s.keys[settings::ACT_MEDKIT]) == "K");
}

// #874: on a controller a prompt names the pad button, and goes back to the key when the keyboard is used.
TEST(prompts_name_the_pad_button_after_pad_input) {
    settings::Settings s;
    CHECK(promptName(s, settings::ACT_RELOAD) == "R");
    pad::State state;
    state.connected = true;
    state.button[pad::FACE_A] = true;
    pad::reader().next(state, 0.016);
    CHECK(promptName(s, settings::ACT_RELOAD) == "X");
    CHECK(promptName(s, settings::ACT_FORWARD) == "LEFT STICK");
    pad::reader().keyboardMouseUsed();
    CHECK(promptName(s, settings::ACT_RELOAD) == "R");
    pad::reader() = pad::Reader();
}

// Both front ends pick the music from the screen (#558).
TEST(music_follows_the_screen) {
    using platform::Screen;
    CHECK(platform::musicModeFor(Screen::Menu, Screen::Menu) == music::MODE_MENU);
    CHECK(platform::musicModeFor(Screen::Debrief, Screen::Menu) == music::MODE_MENU);
    CHECK(platform::musicModeFor(Screen::Playing, Screen::Menu) == music::MODE_PLAY);
    CHECK(platform::musicModeFor(Screen::Paused, Screen::Menu) == music::MODE_PAUSED);
    CHECK(platform::musicModeFor(Screen::Inventory, Screen::Menu) == music::MODE_PAUSED);
    CHECK(platform::musicModeFor(Screen::Settings, Screen::Paused) == music::MODE_PAUSED);
    CHECK(platform::musicModeFor(Screen::Settings, Screen::Menu) == music::MODE_MENU);
}

// Enter deploys only from the map and loadout tabs, so the character and gunsmith footers point at the button (#561).
// Every footer is in capitals, like the hints in the HUD and the backpack (#1152).
TEST(the_menu_footer_offers_enter_only_where_enter_deploys) {
    const std::string enter = "ENTER  DEPLOY";
    CHECK(std::string(menuFooterHint(0)).find(enter) != std::string::npos);
    CHECK(std::string(menuFooterHint(1)).find(enter) != std::string::npos);
    CHECK(std::string(menuFooterHint(2)).find(enter) == std::string::npos);
    CHECK(std::string(menuFooterHint(3)).find(enter) == std::string::npos);
    CHECK(std::string(menuFooterHint(3)).find("DEPLOY") != std::string::npos);
    for (int tab = 0; tab < 4; tab++) {
        for (char c : std::string(menuFooterHint(tab))) {
            CHECK(!std::islower(static_cast<unsigned char>(c)));
        }
    }
}

TEST(losing_window_focus_pauses_only_during_play) {
    using platform::Screen;
    CHECK(platform::pausesForFocus(Screen::Playing, false, false));
    CHECK(platform::pausesForFocus(Screen::Playing, true, true));
    CHECK(!platform::pausesForFocus(Screen::Playing, true, false));
    CHECK(!platform::pausesForFocus(Screen::Paused, false, false));
    CHECK(!platform::pausesForFocus(Screen::Menu, false, true));
    CHECK(!platform::pausesForFocus(Screen::Inventory, false, false));
}

TEST(the_map_briefing_follows_selection_and_conditions) {
    MainMenu menu;
    CHECK(menu.briefingLines().front() == "RANDOM DEPLOYMENT");
    menu.previewMap(4, {env::NIGHT, env::CLEAR});
    const auto operation = menu.briefingLines();
    CHECK(operation.size() == 6);
    CHECK(operation.front().find("IN SECTION GARRISONS") != std::string::npos);
    CHECK(operation[1].find("1. ") == 0 && operation[3].find("3. ") == 0);
    CHECK(operation.back() == "Visibility is reduced.");
    menu.previewMap(1, {env::DAY, env::RAIN});
    CHECK(menu.briefingLines(false).front() == "OPERATION  /  1 SECTION");
    const auto roam = menu.briefingLines(true);
    CHECK(roam.front() == "FREE ROAM");
    CHECK(roam.back() == "Rain masks movement noise.");
}

// Loadout bars compare the hovered gun with the equipped one (#88).
TEST(loadout_stat_bars_compare_with_the_equipped_gun) {
    const StatCompare plain = compareStat(0.62, -1);
    CHECK(plain.base == 0.62 && plain.gain == 0 && plain.loss == 0 && plain.points == 62 && plain.delta == 0);
    const StatCompare better = compareStat(0.8, 0.5);
    CHECK(better.base == 0.5 && std::fabs(better.gain - 0.3) < 1e-9 && better.loss == 0 && better.points == 80 && better.delta == 30);
    const StatCompare worse = compareStat(0.3, 0.75);
    CHECK(worse.base == 0.75 && worse.gain == 0 && std::fabs(worse.loss - 0.45) < 1e-9 && worse.delta == -45);
    CHECK(compareStat(1.4, 0.2).points == 100);   // clamped
}

// A line of the gunsmith's EFFECT OF THE PARTS lights the bar it moves (#1155): every label smith::changes writes
// names a bar, except the magazine and zoom, which no bar shows.
TEST(each_effect_of_the_parts_line_names_its_bar) {
    CHECK(effectBar("DAMAGE") == smith::DAMAGE && effectBar("RECOIL") == smith::CONTROL);
    CHECK(effectBar("ACCURACY") == smith::ACCURACY && effectBar("HIP ACCURACY") == smith::ACCURACY);
    CHECK(effectBar("SIGHTS UP") == smith::HANDLING && effectBar("RELOAD TIME") == smith::HANDLING);
    CHECK(effectBar("WALKING SPEED") == smith::MOBILITY && effectBar("REPORT") == smith::STEALTH);
    CHECK(effectBar("MUZZLE FLASH") == smith::STEALTH);
    CHECK(effectBar("MAGAZINE") < 0 && effectBar("ZOOM") < 0);
}

TEST(the_kit_summary_never_covers_a_gun_list) {
    CHECK(!MainMenu::kitStripCoversGunList());
}

TEST(every_gun_can_be_reached_in_the_scrolling_gun_lists) {
    for (int list = 0; list < 3; list++) {
        MainMenu menu;
        const int count = 24;   // more guns than fit
        double y = 0;
        CHECK(menu.gunRowShown(list, 0, y) && !menu.gunRowShown(list, count - 1, y));
        menu.scrollGunList(list, 1000, count);                 // the wheel, a long way down: stops at the end
        CHECK_MSG(menu.gunRowShown(list, count - 1, y), "list %d", list);
        CHECK(!menu.gunRowShown(list, 0, y));
        menu.scrollGunList(list, -1000, count);
        CHECK(menu.gunRowShown(list, 0, y));
        menu.showGunRow(list, count - 1, count);               // keys: the picked row comes into view
        CHECK(menu.gunRowShown(list, count - 1, y));
        menu.showGunRow(list, 0, count);
        CHECK(menu.gunRowShown(list, 0, y));
    }
    MainMenu few;
    few.scrollGunList(1, 5, 3);   // three secondaries fit: no scrolling
    double y = 0;
    CHECK(few.gunRowShown(1, 0, y) && few.gunRowShown(1, 2, y));
}

TEST(the_picked_loadout_gun_stays_in_view) {
    using namespace loadout;
    MainMenu menu;
    Loadout k;
    k.primary = RPK;                                     // far down the primary list
    k.secondary = USP;
    menu.setKitForTest(k);
    menu.keepKitInView();
    const std::vector<int> prim = [] { std::vector<int> v; for (int i = 0; i < WEAPON_COUNT; i++) if (def(i).primary) v.push_back(i); return v; }();
    const std::vector<int> sec = [] { std::vector<int> v; for (int i = 0; i < WEAPON_COUNT; i++) if (!def(i).primary) v.push_back(i); return v; }();
    const int pi = static_cast<int>(std::find(prim.begin(), prim.end(), RPK) - prim.begin());
    const int si = static_cast<int>(std::find(sec.begin(), sec.end(), USP) - sec.begin());
    double y = 0;
    CHECK(menu.gunRowShown(0, pi, y) && menu.gunRowShown(1, si, y));
}

// The gunsmith with a mouse: press on a part's handle, drag along the gun, let go. Each long gun with a laser on the
// right rail and a light on the left (where they go by default) lets both be dragged both ways, and the optic too.
TEST(gunsmith_drag_slides_parts_along_the_rails_with_the_mouse) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.money = 1000000;
    for (int id = 1; id < attach::COUNT; id++) {
        prof.attOwned |= uint64_t{1} << id;
    }
    // Drag handle `mount` by dx pixels in small steps; returns the slide it ends at (NaN when there is no handle).
    auto drag = [&](MainMenu& menu, int w, int mount, double dx) {
        menu.gunsmithFrameForTest(t.game, prof, w, 0, 0, false, false);   // a frame to place the handles
        double hx = 0, hy = 0;
        if (!menu.smithHandle(mount, hx, hy)) {
            return std::nan("");
        }
        menu.gunsmithFrameForTest(t.game, prof, w, hx, hy, true, true);   // press on it
        CHECK_MSG(menu.smithDragMount() == mount, "%s: pressed on handle %d, dragging %d", def(w).name, mount, menu.smithDragMount());
        for (int k = 1; k <= 12; k++) {
            menu.gunsmithFrameForTest(t.game, prof, w, hx + dx * k / 12.0, hy + (k % 3) - 1, false, true);
        }
        menu.gunsmithFrameForTest(t.game, prof, w, hx + dx, hy, false, false);   // let go
        CHECK(menu.smithDragMount() == 0 && menu.smithRailMenu() < 0);         // a drag, not a click: no menu
        const attach::Fit& f = prof.fit[w];
        return mount == 1 ? f.opticSlide : f.slideOf(mount == 2 ? attach::LASER : mount == 3 ? attach::GRIP : attach::LIGHT);
    };
    for (int w : {M4, AK, SMG, LMG}) {
        attach::Fit& f = prof.fit[w];
        f = attach::Fit{};
        if (attach::fits(w, attach::RAIL_KIT)) {
            f[attach::RAIL] = attach::RAIL_KIT;       // the AK and MP5 wear a handguard rail and an optic mount here
            f[attach::MOUNT] = attach::OPTIC_MOUNT;
        }
        f[attach::LASER] = attach::LASER_RED;
        f[attach::LIGHT] = attach::FLASHLIGHT;
        f[attach::OPTIC] = attach::fits(w, attach::HOLO) ? attach::HOLO : attach::NONE;
        f.clampMounts(w);
        CHECK(f.laserSide == attach::SIDE_RIGHT && f.lightSide == attach::SIDE_LEFT);
        for (int mount : {1, 2, 4}) {
            if (mount == 1 && f[attach::OPTIC] == attach::NONE) {
                continue;
            }
            for (double dx : {-160.0, 160.0}) {
                MainMenu menu;
                const double before = mount == 1 ? f.opticSlide : f.slideOf(mount == 2 ? attach::LASER : attach::LIGHT);
                const double after = drag(menu, w, mount, dx);
                CHECK_MSG(!std::isnan(after), "%s: no handle %d", def(w).name, mount);
                // It moves the way the mouse went (160 px is several cm), or as far as there is room that way.
                const int slot = mount == 2 ? attach::LASER : attach::LIGHT;
                const double dir = dx > 0 ? 1 : -1;
                const bool flush = mount == 1 ? std::fabs(after - (dx > 0 ? attach::Fit::kSlideMax : attach::Fit::kSlideMin)) < 1e-9
                                              : !attach::Fit(f).shove(w, slot, dir);
                CHECK_MSG((after - before) * dir > 0.3 || (flush && (after - before) * dir >= 0),
                          "%s handle %d dragged %+.0f px: %.2f -> %.2f", def(w).name, mount, dx, before, after);
            }
        }
    }
    // A press and release without moving is a click: it opens the part's menu instead.
    MainMenu menu;
    menu.gunsmithFrameForTest(t.game, prof, M4, 0, 0, false, false);
    double hx = 0, hy = 0;
    CHECK(menu.smithHandle(2, hx, hy));
    menu.gunsmithFrameForTest(t.game, prof, M4, hx, hy, true, true);
    menu.gunsmithFrameForTest(t.game, prof, M4, hx + 1, hy, false, false);
    CHECK(menu.smithRailMenu() == 10 + attach::LASER);
    // The handle is at the laser's lens; a press on the back of the module (30 px behind it) picks the laser up too.
    MainMenu m2;
    m2.gunsmithFrameForTest(t.game, prof, M4, 0, 0, false, false);
    CHECK(m2.smithHandle(2, hx, hy));
    m2.gunsmithFrameForTest(t.game, prof, M4, hx - 30, hy, true, true);
    CHECK(m2.smithDragMount() == 2);
}

// The gunsmith without a parts tray: a dot on each rail (and the muzzle and magazine) opens a dropdown of what fits there;
// a part not yet owned asks before money changes hands.
namespace {
// Click dot `spot`, then the dropdown entry whose code is `code` (attachment id, or 1000 + finish). False if not offered.
bool pickFromDot(MainMenu& menu, GameTest& t, Profile& prof, int w, int spot, int code) {
    menu.gunsmithFrameForTest(t.game, prof, w, 0, 0, false, false);
    if (menu.smithRailMenu() >= 0) {   // a dropdown left open: a click on nothing shuts it
        menu.gunsmithFrameForTest(t.game, prof, w, 5, 5, true, true);
        menu.gunsmithFrameForTest(t.game, prof, w, 5, 5, false, false);
    }
    double sx = 0, sy = 0;
    if (!menu.smithSpot(spot, sx, sy)) {
        return false;
    }
    menu.gunsmithFrameForTest(t.game, prof, w, sx, sy, true, true);
    menu.gunsmithFrameForTest(t.game, prof, w, sx, sy, false, false);
    const std::vector<int> ids = menu.smithMenuIds();
    for (size_t i = 0; i < ids.size(); i++) {
        if (ids[i] == code) {
            double ex = 0, ey = 0;
            CHECK(menu.smithMenuEntry(i, ex, ey));
            menu.gunsmithFrameForTest(t.game, prof, w, ex, ey, false, false);   // hover
            menu.gunsmithFrameForTest(t.game, prof, w, ex, ey, true, true);
            menu.gunsmithFrameForTest(t.game, prof, w, ex, ey, false, false);
            return true;
        }
    }
    return false;
}
void pressConfirm(MainMenu& menu, GameTest& t, Profile& prof, int w, bool buy) {
    double bx = 0, by = 0;
    CHECK(menu.smithConfirmButton(buy, bx, by));
    menu.gunsmithFrameForTest(t.game, prof, w, bx, by, false, false);
    menu.gunsmithFrameForTest(t.game, prof, w, bx, by, true, true);
    menu.gunsmithFrameForTest(t.game, prof, w, bx, by, false, false);
}
}

TEST(gunsmith_dots_show_only_where_something_can_go) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    MainMenu menu;
    double x, y;
    menu.gunsmithFrameForTest(t.game, prof, REVOLVER, 0, 0, false, false);
    for (int i = 0; i < 4; i++) {
        CHECK_MSG(!menu.smithSpot(i, x, y), "revolver rail dot %d", i);   // no rails and no mounts for the revolver
    }
    menu.gunsmithFrameForTest(t.game, prof, M9, 0, 0, false, false);
    CHECK(menu.smithSpot(3, x, y));   // the M9's under rail
    menu.gunsmithFrameForTest(t.game, prof, AK, 0, 0, false, false);
    CHECK(menu.smithSpot(0, x, y) && menu.smithSpot(1, x, y) && menu.smithSpot(3, x, y));   // where a mount or kit goes
    menu.gunsmithFrameForTest(t.game, prof, MACHINE_PISTOL, 0, 0, false, false);
    CHECK(menu.smithSpot(3, x, y) && !menu.smithSpot(0, x, y) && !menu.smithSpot(1, x, y));
}

TEST(the_ak_top_dot_offers_an_optic_mount_and_then_optics) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.money = 5000;
    prof.fit[AK] = attach::Fit{};
    MainMenu menu;
    CHECK(!pickFromDot(menu, t, prof, AK, 0, attach::HOLO));      // no top rail: no sights offered
    CHECK(pickFromDot(menu, t, prof, AK, 0, attach::OPTIC_MOUNT));
    pressConfirm(menu, t, prof, AK, true);
    CHECK(prof.fit[AK][attach::MOUNT] == attach::OPTIC_MOUNT && prof.money == 5000 - attach::def(attach::OPTIC_MOUNT).price);
    CHECK(pickFromDot(menu, t, prof, AK, 0, attach::HOLO));
}

TEST(picking_an_unowned_part_asks_before_buying) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.money = 1000;
    prof.fit[M4] = attach::Fit{};
    MainMenu menu;
    CHECK(pickFromDot(menu, t, prof, M4, 0, attach::HOLO));
    CHECK(menu.smithConfirming() == attach::HOLO);                  // asked, nothing paid or fitted yet
    CHECK(prof.money == 1000 && prof.fit[M4][attach::OPTIC] == attach::NONE);
    pressConfirm(menu, t, prof, M4, false);                         // cancel
    CHECK(menu.smithConfirming() == 0 && prof.money == 1000 && prof.fit[M4][attach::OPTIC] == attach::NONE);
    CHECK(pickFromDot(menu, t, prof, M4, 0, attach::HOLO));
    pressConfirm(menu, t, prof, M4, true);                          // buy
    CHECK(prof.money == 1000 - attach::def(attach::HOLO).price && prof.fit[M4][attach::OPTIC] == attach::HOLO);
    CHECK(prof.ownsAttachment(attach::HOLO));
    // Owned: no question the next time.
    CHECK(pickFromDot(menu, t, prof, M4, 0, attach::ACOG) && menu.smithConfirming() == attach::ACOG);
    pressConfirm(menu, t, prof, M4, false);
    prof.fit[M4][attach::OPTIC] = attach::NONE;
    CHECK(pickFromDot(menu, t, prof, M4, 0, attach::HOLO));
    CHECK(menu.smithConfirming() == 0 && prof.fit[M4][attach::OPTIC] == attach::HOLO);
    // Not enough money: refused at the question, with a notice.
    prof.money = 10;
    CHECK(pickFromDot(menu, t, prof, M4, 4, attach::SUPPRESSOR));
    pressConfirm(menu, t, prof, M4, true);
    CHECK(prof.fit[M4][attach::MUZZLE] == attach::NONE && prof.money == 10 && menu.smithNotice() == "NOT ENOUGH MONEY");
}

TEST(a_skin_is_bought_from_the_part_menu) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.money = 400;
    prof.attOwned |= uint64_t{1} << attach::SUPPRESSOR;
    prof.fit[M4] = attach::Fit{};
    prof.fit[M4][attach::MUZZLE] = attach::SUPPRESSOR;
    MainMenu menu;
    CHECK(pickFromDot(menu, t, prof, M4, 4, 1000 + 2));             // the muzzle dot: a finish for the can
    CHECK(menu.smithConfirming() == attach::SUPPRESSOR && menu.smithConfirmSkin() == 2);
    pressConfirm(menu, t, prof, M4, true);
    CHECK(prof.money == 400 - bal::SKIN_PRICE && prof.ownsSkin(attach::SUPPRESSOR, 2) && prof.fit[M4].skin[attach::MUZZLE] == 2);
    CHECK(pickFromDot(menu, t, prof, M4, 4, 1000 + 0));             // back to as made: free, no question
    CHECK(menu.smithConfirming() == 0 && prof.fit[M4].skin[attach::MUZZLE] == 0);
    CHECK(pickFromDot(menu, t, prof, M4, 4, 1000 + 2));             // owned now: no question, no charge
    CHECK(menu.smithConfirming() == 0 && prof.fit[M4].skin[attach::MUZZLE] == 2 && prof.money == 400 - bal::SKIN_PRICE);
}

TEST(a_purchase_question_in_the_gunsmith_is_dropped_when_the_tab_changes) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.money = 1000000;
    prof.fit[M4] = attach::Fit{};
    MainMenu menu;
    CHECK(pickFromDot(menu, t, prof, M4, 0, attach::HOLO));
    CHECK(menu.smithConfirming() == attach::HOLO);
    menu.openTab(0);
    CHECK(menu.smithConfirming() == 0 && prof.fit[M4][attach::OPTIC] == attach::NONE && prof.money == 1000000);
}

TEST(the_mouse_wheel_has_names_on_the_keybinds_page) {
    CHECK(keyName(settings::kWheelUp) == "WHEEL UP");
    CHECK(keyName(settings::kWheelDown) == "WHEEL DOWN");
}

TEST(every_keybind_fits_on_the_keybinds_page) {
    CHECK(SettingsMenu::keyLayoutFits());
    CHECK(SettingsMenu::rowsFit());
    // (#98) Every settings row is on a page, and the AUDIO page opens on its first row.
    for (int r = 0; r < SettingsMenu::rowCount(); r++) {
        CHECK(SettingsMenu::pageOfRow(r) >= 0 && SettingsMenu::pageOfRow(r) < SettingsMenu::pageCount());
    }
    CHECK(SettingsMenu::pageCount() == 4 && SettingsMenu::pageOfRow(0) == 0);   // GAME, AUDIO, CONTROLLER, DISPLAY
    {
        SettingsMenu m;
        m.openPage(1);
        CHECK(m.page() == 1);
        m.openPage(9);
        CHECK(m.page() == SettingsMenu::pageCount() - 1);
    }   // the settings rows close up as rows are added   // the last action (FLIP MAGNIFIER) is inside the panel, not off screen
}

TEST(picking_a_scope_takes_the_magnifier_off_and_says_so) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.attOwned |= (uint64_t{1} << attach::MAGNIFIER_3X) | (uint64_t{1} << attach::ACOG);
    prof.fit[M4] = attach::Fit{};
    prof.fit[M4][attach::MAGNIFIER] = attach::MAGNIFIER_3X;
    prof.fit[M4].clampMounts(M4);
    MainMenu menu;
    CHECK(pickFromDot(menu, t, prof, M4, 0, attach::ACOG));            // offered, not hidden
    CHECK(prof.fit[M4][attach::OPTIC] == attach::ACOG && prof.fit[M4][attach::MAGNIFIER] == attach::NONE);
    CHECK(prof.ownsAttachment(attach::MAGNIFIER_3X));
    CHECK(menu.smithNotice().find("3X MAGNIFIER CAME OFF") != std::string::npos);
}

TEST(taking_off_a_mount_says_what_came_off_with_it) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Profile& prof = t.profile();
    prof.attOwned |= (uint64_t{1} << attach::OPTIC_MOUNT) | (uint64_t{1} << attach::HOLO);
    prof.fit[AK] = attach::Fit{};
    prof.fit[AK][attach::MOUNT] = attach::OPTIC_MOUNT;
    prof.fit[AK][attach::OPTIC] = attach::HOLO;
    prof.fit[AK].clampMounts(AK);
    MainMenu menu;
    // The top dot's TAKE OFF row has code 0 (as NO OPTIC does): it is the last row.
    menu.gunsmithFrameForTest(t.game, prof, AK, 5, 5, true, true);
    menu.gunsmithFrameForTest(t.game, prof, AK, 5, 5, false, false);
    double sx, sy;
    CHECK(menu.smithSpot(0, sx, sy));
    menu.gunsmithFrameForTest(t.game, prof, AK, sx, sy, true, true);
    menu.gunsmithFrameForTest(t.game, prof, AK, sx, sy, false, false);
    const std::vector<int> ids = menu.smithMenuIds();
    CHECK(!ids.empty());
    double ex, ey;
    CHECK(menu.smithMenuEntry(ids.size() - 1, ex, ey));
    menu.gunsmithFrameForTest(t.game, prof, AK, ex, ey, false, false);
    menu.gunsmithFrameForTest(t.game, prof, AK, ex, ey, true, true);
    CHECK(prof.fit[AK][attach::MOUNT] == attach::NONE && prof.fit[AK][attach::OPTIC] == attach::NONE);
    CHECK(menu.smithNotice().find("HOLOGRAPHIC CAME OFF") != std::string::npos);
}

TEST(scripted_capture_applies_the_selected_kit_camera_and_world_state) {
    platform::GameLaunch launch;
    const char* args[] = {"game", "--screenshot", "fixture.png", "--layout", "3", "--seed", "1",
        "--frames", "8", "--aim", "--fire", "--fixed-step", "--time", "2", "--weather", "1", "--primary", "1",
        "--secondary", "6", "--weapon", "1", "--utils", "0", "3", "--nvg", "1", "--nvg-on",
        "--money", "123", "--pack", "--settings", "--floor", "--yaw", "0.75", "--pitch", "-0.3",
        "--crouch", "--air", "0.4", "--third-person", "--orbit", "1.2", "--smoke", "0"};
    CHECK(launch.parse(std::size(args), args));
    CHECK(launch.initialScreen() == platform::Screen::Inventory);
    CHECK(launch.fixedStep && launch.screenshotFrames == 8);
    CHECK(launch.options.profilePath.empty() && launch.options.settingsPath.empty());
    CHECK(launch.options.env.time == env::NIGHT && launch.options.env.weather == env::RAIN);
    GameTest t(launch.options.layout, launch.options.seed);
    MainMenu menu;
    inv::Bag bag;
    launch.prepare(t.game, menu, bag);
    CHECK(t.game.currentLoadout().primary == 1 && t.game.currentLoadout().secondary == 6);
    CHECK(t.game.currentLoadout().utils[3] > 0);   // smoke is taken (the pack may trim what the belt cannot hold)
    CHECK(t.game.profile().money == 123 && t.nvgIsOn());
    CHECK(t.level() != 0 && t.player().weapon == 1);
    CHECK(t.player().angle == .75 && t.player().pitch == -.3 && t.player().crouched);
    CHECK(t.orbitYaw() == 1.2 && !t.smokes().empty());
    CHECK(bag.util[loadout::UTIL_FLASH] == t.game.backpackBag().util[loadout::UTIL_FLASH] + 3);
    for (int frame = 0; frame < 8; ++frame) {
        launch.frameInput(t.game, frame);
        CHECK(t.player().jumpH == .4 && t.heldInput().aimHeld);
        CHECK(t.heldInput().fireHeld == (frame >= 5));
    }
}

int main(int argc, char** argv) {
    return test::runTests(argc, argv);
}

TEST(the_launcher_takes_the_sun_shadow_split_count) {
    platform::GameLaunch launch;
    CHECK(launch.shadowSplits == 3);   // W09: three PSSM splits by default
    const char* argv[] = {"fpsgame", "--shadow-splits", "1"};
    CHECK(launch.parse(3, const_cast<char**>(argv)) && launch.shadowSplits == 1);
}

// ---- ranks: the launcher's lock switch (#104 review) ----

TEST(rank_locks_are_on_for_real_play_and_off_for_unlock_all_and_screenshots) {
    auto locksFor = [](std::vector<const char*> args, bool* readOnly = nullptr) {
        args.insert(args.begin(), "fpsgame");
        platform::GameLaunch l;
        CHECK(l.parse(static_cast<int>(args.size()), args.data()));
        if (readOnly) *readOnly = l.options.profileReadOnly;
        return l.options.locks;
    };
    bool ro = true;
    CHECK(locksFor({}, &ro) && !ro);
    CHECK(!locksFor({"--unlock-all"}, &ro) && ro);   // an unlock-all session never writes the profile
    CHECK(!locksFor({"--screenshot", "x.png"}));
    CHECK(locksFor({"--screenshot", "x.png", "--locked"}));
}

TEST(nothing_bought_in_an_unlock_all_session_is_saved) {
    const char* path = "build/test_profile_unlock_all.txt";
    {
        Profile fresh;
        fresh.money = 5000;
        CHECK(fresh.save(path));
    }
    const char* argv[] = {"fpsgame", "--unlock-all"};
    platform::GameLaunch l;
    CHECK(l.parse(2, argv));
    l.options.profilePath = path;   // (never the player's real file in a test)
    l.options.enemies = false;
    {
        Audio audio;
        Game game(audio, "assets", l.options);
        CHECK(game.profile().buyOrEquipHelmet(5));   // rank 24 helmet at rank 1: allowed this session
        game.requestProfileSave();
        game.flushProfile();
        game.saveProfile();
    }
    Profile after;
    CHECK(after.load(path));
    after.locks = true;
    CHECK(after.money == 5000 && !after.ownsHelmet(5) && !after.unlocked(prog::HELMET, 5));
    std::remove(path);
}

TEST(launch_gear_flags_only_apply_to_screenshot_runs) {
    const char* argv[] = {"fpsgame", "--helmet", "5", "--money", "99999"};
    platform::GameLaunch l;
    CHECK(l.parse(5, argv));
    l.options.profilePath = "";   // no file: a fresh profile
    l.options.enemies = false;
    Audio audio;
    Game game(audio, "assets", l.options);
    MainMenu menu;
    inv::Bag bag;
    l.prepare(game, menu, bag);
    CHECK(game.profile().helmet == 0 && game.profile().money == 0);
}

// Killed with a checkpoint (#77): the debrief offers CHECKPOINT (picked first) as well as RESTART.
TEST(the_debrief_offers_the_checkpoint_after_a_death_that_has_one) {
    DebriefMenu d;
    d.open(true, false);
    CHECK(d.items() == 3);
    CHECK(d.actionAt(1) == MenuAction::Restart);
    d.open(true, true);
    CHECK(d.items() == 4);
    CHECK(d.actionAt(0) == MenuAction::MainMenu);
    CHECK(d.actionAt(1) == MenuAction::RetryCheckpoint);
    CHECK(d.actionAt(2) == MenuAction::Restart);
    CHECK(d.actionAt(3) == MenuAction::NextMap);
    CHECK(d.actionAt(4) == MenuAction::None);
}

// #843: after a loss the report opens on the button that keeps the run, checkpoint or not.
TEST(the_debrief_focuses_retry_after_a_loss) {
    DebriefMenu d;
    d.open(true, false, true);
    CHECK(d.actionAt(d.focus()) == MenuAction::Restart);
    d.open(true, true);
    CHECK(d.actionAt(d.focus()) == MenuAction::RetryCheckpoint);
    d.open(true);   // a win: the run is banked, MAIN MENU is fine
    CHECK(d.actionAt(d.focus()) == MenuAction::MainMenu);
}

TEST(the_debrief_skips_its_animation_when_opened_for_a_capture) {
    DebriefMenu d;
    d.open();
    CHECK(d.barFraction() == 0.0);
    d.open(true);
    CHECK(d.barFraction() == 1.0);
}

// ---- main menu backdrop (#202) ----

TEST(browsing_maps_rebuilds_the_backdrop_once_after_the_last_change) {
    platform::BackdropPreview p;
    int builds = 0;
    for (int i = 0; i < 6; i++) {   // six arrow presses, a tenth of a second apart
        p.mapChanged();
        builds += p.due(0.1) ? 1 : 0;
    }
    CHECK(builds == 0 && p.pending());
    for (int i = 0; i < 10; i++) builds += p.due(0.05) ? 1 : 0;   // then half a second of nothing
    CHECK(builds == 1 && !p.pending());
    p.mapChanged();
    p.cancel();   // PLAY pressed while waiting: PLAY builds instead
    CHECK(!p.pending() && !p.due(1.0));
}

TEST(the_menu_relights_for_a_new_sky_and_plays_the_level_it_shows) {
    GameTest t(3, 5, true);
    t.game.setEnvChoice({0, 0});
    t.game.newLevel(3);
    platform::BackdropPreview p;
    platform::MenuLoad pending = platform::MenuLoad::None;
    const loadout::Loadout kit;
    // Browse to another map and straight back: nothing to rebuild.
    platform::menuSelectionChanged(t.game, 4, {0, 0}, kit, p, pending);
    CHECK(p.pending());
    platform::menuSelectionChanged(t.game, 3, {0, 0}, kit, p, pending);
    CHECK(!p.pending() && pending == platform::MenuLoad::None);
    // The same sky again (a pill clicked twice): nothing either.
    platform::menuSelectionChanged(t.game, 3, {0, 0}, kit, p, pending);
    CHECK(pending == platform::MenuLoad::None);
    // A new sky on the same map: relit behind a LOADING frame, not regenerated.
    platform::menuSelectionChanged(t.game, 3, {2, 1}, kit, p, pending);
    CHECK(pending == platform::MenuLoad::Relight);
    const std::string name = t.mapName();
    CHECK(!platform::runMenuLoad(t.game, 3, {2, 1}, kit, pending) && pending == platform::MenuLoad::None);
    CHECK(t.mapName() == name && t.envNow().time == 2);
    // PLAY on it: played at once.
    CHECK(platform::menuPlay(t.game, 3, {2, 1}, kit, p, pending));
    // Once played, PLAY again builds afresh behind a LOADING frame.
    t.run(0.1);
    CHECK(!platform::menuPlay(t.game, 3, {2, 1}, kit, p, pending) && pending == platform::MenuLoad::Play);
    CHECK(platform::runMenuLoad(t.game, 3, {2, 1}, kit, pending));
}

TEST(play_while_a_new_map_is_waiting_builds_that_map) {
    GameTest t(3, 5, true);
    platform::BackdropPreview p;
    platform::MenuLoad pending = platform::MenuLoad::None;
    const loadout::Loadout kit;
    platform::menuSelectionChanged(t.game, 4, t.game.envChoiceNow(), kit, p, pending);
    CHECK(!platform::menuPlay(t.game, 4, t.game.envChoiceNow(), kit, p, pending));
    CHECK(pending == platform::MenuLoad::Play && !p.pending());
    CHECK(platform::runMenuLoad(t.game, 4, t.game.envChoiceNow(), kit, pending));
    CHECK(t.game.playedLayout() == 4);
}

// ---- the paused picture is drawn once (#207) ----

TEST(only_screens_where_the_game_stands_still_keep_its_picture) {
    using platform::Screen;
    CHECK(platform::worldStandsStill(Screen::Paused, Screen::Menu));
    CHECK(platform::worldStandsStill(Screen::Inventory, Screen::Menu));
    CHECK(platform::worldStandsStill(Screen::Debrief, Screen::Menu));
    CHECK(platform::worldStandsStill(Screen::Settings, Screen::Paused));
    CHECK(!platform::worldStandsStill(Screen::Settings, Screen::Menu));   // over the live menu backdrop
    CHECK(!platform::worldStandsStill(Screen::Playing, Screen::Paused));
    CHECK(!platform::worldStandsStill(Screen::Menu, Screen::Paused));
    settings::Settings a, b;
    b.mouseSens = 2.0;
    b.masterVolume = 0.3;
    CHECK(!platform::settingsChangePicture(a, b));   // a slider that does not change the picture keeps it
    b.lens = (a.lens + 1) % 3;
    CHECK(platform::settingsChangePicture(a, b));
}

namespace {

MenuInput key(bool MenuInput::*field) {
    MenuInput in;
    in.*field = true;
    return in;
}

MenuInput clickAt(double x, double y) {
    MenuInput in;
    in.click = true;
    in.mx = x;
    in.my = y;
    return in;
}

// Opens the pause prompt for item `item` (down presses from RESUME, then Enter).
void pauseChoose(PauseMenu& p, int item) {
    for (int i = 0; i < item; i++) {
        CHECK(p.step(key(&MenuInput::down)) == MenuAction::None);
    }
    CHECK(p.step(key(&MenuInput::enter)) == MenuAction::None);
}

} // namespace

TEST(esc_on_the_main_menu_asks_before_quitting) {
    MainMenu m;
    CHECK(m.quitStep(key(&MenuInput::esc)) == MenuAction::None);
    CHECK(m.quitPrompt().isOpen() && m.quitPrompt().focus() == 1);   // CANCEL is the focused answer
    CHECK(m.quitStep(key(&MenuInput::enter)) == MenuAction::None);   // Enter on CANCEL
    CHECK(!m.quitPrompt().isOpen());
    m.quitStep(key(&MenuInput::esc));
    CHECK(m.quitStep(key(&MenuInput::esc)) == MenuAction::None && !m.quitPrompt().isOpen());   // second Esc cancels
    m.askQuit();   // the QUIT button
    CHECK(m.quitStep(key(&MenuInput::left)) == MenuAction::None && m.quitPrompt().focus() == 0);
    CHECK(m.quitStep(key(&MenuInput::enter)) == MenuAction::Quit);
    m.askQuit();
    double x, y;
    ConfirmPrompt::buttonCentre(0, x, y);
    CHECK(m.quitStep(clickAt(x, y)) == MenuAction::Quit);
    m.askQuit();
    ConfirmPrompt::buttonCentre(1, x, y);
    CHECK(m.quitStep(clickAt(x, y)) == MenuAction::None && !m.quitPrompt().isOpen());
}

TEST(pause_quit_main_menu_and_restart_ask_first) {
    const struct { int item; MenuAction act; } cases[] = {
        {1, MenuAction::Restart}, {2, MenuAction::NewMap}, {3, MenuAction::Loadout}, {6, MenuAction::MainMenu},
        {7, MenuAction::Quit}};
    for (const auto& c : cases) {
        PauseMenu p;
        pauseChoose(p, c.item);
        CHECK(p.prompt().isOpen() && p.prompt().focus() == 1);
        // Esc cancels the prompt and does not resume or act.
        CHECK(p.step(key(&MenuInput::esc)) == MenuAction::None && !p.prompt().isOpen());
        // Confirm with the keyboard.
        CHECK(p.step(key(&MenuInput::enter)) == MenuAction::None && p.prompt().isOpen());   // still on that item
        CHECK(p.step(key(&MenuInput::left)) == MenuAction::None);
        CHECK(p.step(key(&MenuInput::enter)) == c.act);
        CHECK(!p.prompt().isOpen());
        // Confirm with the mouse, cancel with the mouse.
        PauseMenu q;
        double x, y;
        PauseMenu::itemCentre(c.item, x, y);
        CHECK(q.step(clickAt(x, y)) == MenuAction::None && q.prompt().isOpen());
        ConfirmPrompt::buttonCentre(1, x, y);
        CHECK(q.step(clickAt(x, y)) == MenuAction::None && !q.prompt().isOpen());
        PauseMenu::itemCentre(c.item, x, y);
        q.step(clickAt(x, y));
        ConfirmPrompt::buttonCentre(0, x, y);
        CHECK(q.step(clickAt(x, y)) == c.act);
    }
}

TEST(pause_resume_and_settings_need_no_confirmation) {
    PauseMenu p;
    CHECK(p.step(key(&MenuInput::esc)) == MenuAction::Resume);
    CHECK(p.step(key(&MenuInput::enter)) == MenuAction::Resume);   // RESUME is the first item
    CHECK(!p.prompt().isOpen());
    for (int i = 0; i < 4; i++) {
        p.step(key(&MenuInput::down));
    }
    CHECK(p.step(key(&MenuInput::enter)) == MenuAction::Settings && !p.prompt().isOpen());
}

// #879: CONTROLS opens a reference on the pause menu; Esc (or Enter, or a click) closes it without resuming.
TEST(pause_controls_opens_and_closes_without_resuming) {
    PauseMenu p;
    pauseChoose(p, 5);
    CHECK(p.controlsOpen() && !p.prompt().isOpen());
    CHECK(p.step(key(&MenuInput::down)) == MenuAction::None && p.controlsOpen());
    CHECK(p.step(key(&MenuInput::esc)) == MenuAction::None && !p.controlsOpen());
    CHECK(p.step(key(&MenuInput::enter)) == MenuAction::None && p.controlsOpen());   // still on that item
}

// ---- backpack screen (#145) ----

namespace {
inv::Bag packWith(int primaryMags, int boxes, int medkits, int utils) {
    inv::Bag b;
    b.backpack = pack::LARGE;
    b.s[0] = inv::makeStock(loadout::M4, 30, 30 * primaryMags, primaryMags, boxes * 90, boxes);
    b.s[1] = inv::makeStock(loadout::M9, 12, 24, 2, 0, 0);
    b.medkits = medkits;
    b.util[loadout::UTIL_FRAG] = utils;
    b.equipped[0] = loadout::UTIL_FLASH;
    return b;
}
std::vector<InventoryScreen::Rect> shownItems(const inv::Bag& b) {
    std::vector<InventoryScreen::Rect> out;
    InventoryScreen::Rect r;
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < 64; i++) {
            if (InventoryScreen::itemRect(b, {inv::Kind::Mag, s, i}, r)) out.push_back(r);
            if (InventoryScreen::itemRect(b, {inv::Kind::Box, s, i}, r)) out.push_back(r);
        }
    }
    for (int i = 0; i < 64; i++) {
        if (InventoryScreen::itemRect(b, {inv::Kind::Medkit, 0, i}, r)) out.push_back(r);
        if (InventoryScreen::itemRect(b, {inv::Kind::Util, 0, i}, r)) out.push_back(r);
        if (InventoryScreen::itemRect(b, {inv::Kind::Equip, 0, i}, r)) out.push_back(r);
    }
    return out;
}
} // namespace

TEST(backpack_items_sit_in_a_grid_inside_the_panel_without_overlapping) {
    for (const inv::Bag& b : {packWith(1, 0, 0, 0), packWith(4, 2, 1, 3), packWith(40, 20, 3, 30)}) {
        const InventoryScreen::Rect p = InventoryScreen::panelRect(b);
        CHECK(p.y >= 0 && p.y + p.h <= cfg::HEIGHT && p.x >= 0 && p.x + p.w <= cfg::WIDTH);
        const std::vector<InventoryScreen::Rect> items = shownItems(b);
        CHECK(!items.empty());
        for (size_t i = 0; i < items.size(); i++) {
            const InventoryScreen::Rect& a = items[i];
            CHECK(a.x >= p.x && a.y >= p.y && a.x + a.w <= p.x + p.w && a.y + a.h <= p.y + p.h);
            for (size_t j = i + 1; j < items.size(); j++) {
                const InventoryScreen::Rect& c = items[j];
                CHECK_MSG(a.x + a.w <= c.x || c.x + c.w <= a.x || a.y + a.h <= c.y || c.y + c.h <= a.y, "items %zu and %zu", i, j);
            }
        }
    }
}

TEST(backpack_panel_fits_its_contents_instead_of_leaving_empty_rows) {
    const InventoryScreen::Rect few = InventoryScreen::panelRect(packWith(1, 0, 0, 0));
    const InventoryScreen::Rect many = InventoryScreen::panelRect(packWith(20, 8, 3, 12));
    CHECK(few.h + 150 < many.h);
    // The ammo boxes start right under the last row of magazines.
    const inv::Bag b = packWith(2, 1, 0, 0);
    InventoryScreen::Rect mag, box;
    CHECK(InventoryScreen::itemRect(b, {inv::Kind::Mag, 0, 0}, mag) && InventoryScreen::itemRect(b, {inv::Kind::Box, 0, 0}, box));
    CHECK(box.y > mag.y + mag.h && box.y - (mag.y + mag.h) < 40);
}

TEST(backpack_tooltip_names_the_item_its_rounds_gun_and_weight) {
    const inv::Bag b = packWith(2, 1, 1, 1);
    const std::vector<std::string> mag = InventoryScreen::tooltip(b, {inv::Kind::Mag, 0, 0});
    CHECK(mag.size() >= 4 && mag[0] == "MAGAZINE" && mag[1] == "30 / 30 ROUNDS");
    CHECK(mag[2].find(loadout::def(loadout::M4).name) != std::string::npos && mag[2].find("5.56") != std::string::npos);
    CHECK(mag.back().find("WEIGHT") == 0 && mag.back().find("KG") != std::string::npos);
    const std::vector<std::string> box = InventoryScreen::tooltip(b, {inv::Kind::Box, 0, 0});
    CHECK(box[0] == "AMMO BOX" && box[1] == "90 ROUNDS");
    CHECK(InventoryScreen::tooltip(b, {inv::Kind::Medkit, 0, 0})[0] == "MEDKIT");
    CHECK(InventoryScreen::tooltip(b, {inv::Kind::Util, 0, 0})[0] == loadout::utilDef(loadout::UTIL_FRAG).name);
    CHECK(InventoryScreen::tooltip(b, {inv::Kind::Equip, 0, 0})[0] == loadout::utilDef(loadout::UTIL_FLASH).name);
    CHECK(InventoryScreen::tooltip(b, {inv::Kind::Mag, 0, 9}).empty());   // no such magazine
}

TEST(magazine_icon_shows_how_full_it_is) {
    CHECK(InventoryScreen::magRoundMarks(0, 30) == 0);
    CHECK(InventoryScreen::magRoundMarks(30, 30) == InventoryScreen::kMagMarks);
    CHECK(InventoryScreen::magRoundMarks(1, 30) == 1);                                   // one round still shows
    CHECK(InventoryScreen::magRoundMarks(29, 30) == InventoryScreen::kMagMarks - 1);     // never looks full when it is not
    CHECK(InventoryScreen::magRoundMarks(15, 30) > InventoryScreen::magRoundMarks(8, 30));
}
