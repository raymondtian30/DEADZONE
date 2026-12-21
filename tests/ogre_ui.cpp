// Headless lifetime checks for the Metal GameUi: profile saving on teardown and focus loss (P17a, P17b).
#include "platform/ogre/GameUi.h"
#include "ui/MenuInput.h"
#include "TestRunner.h"
#include <cmath>
#include <cstdio>
#include <fstream>

struct GameTest {
    static bool cooking(const Game& g) { return g.gDown; }
    static bool forward(const Game& g) { return g.input.forward; }
    static void takeCheckpoint(Game& g, int stage) { g.takeCheckpoint(stage); }
    static void thirdPerson(Game& g) { g.thirdPerson = true; }
    static double orbitYaw(const Game& g) { return g.orbitYaw; }
    static double yaw(const Game& g) { return g.player.angle; }
};

namespace {
const char* kProfile = "build/ogre-ui-test-profile.txt";
const platform::WindowSize kSize{cfg::WIDTH, cfg::HEIGHT, cfg::WIDTH, cfg::HEIGHT};

GameOptions options(const std::string& profilePath) {
    GameOptions o;
    o.layout = 3;
    o.seed = 7;
    o.enemies = o.traffic = o.reinforcements = false;
    o.profilePath = profilePath;
    return o;
}

platform::GameLaunch playLaunch() {
    platform::GameLaunch launch;
    launch.screenshotPath = "fixture";   // start on the play screen
    return launch;
}
} // namespace

TEST(destroying_the_metal_ui_saves_experience_scored_since_the_last_save) {
    std::remove(kProfile);
    Audio audio;
    Game game(audio, "assets", options(kProfile));
    {
        const auto launch = playLaunch();
        platform::GameUi ui(audio, game, launch);
        game.profile().money = 4321;
        game.profile().xp = 987;
    }
    Profile saved;
    CHECK(saved.load(kProfile));
    CHECK(saved.money == 4321);
    CHECK(saved.xp == 987);
    std::remove(kProfile);
}

TEST(menu_frames_flush_pending_profile_changes_without_a_gameplay_tick) {
    std::remove(kProfile);
    Audio audio;
    Game game(audio, "assets", options(kProfile));
    platform::GameLaunch launch;
    platform::GameUi ui(audio, game, launch);
    game.profile().money = 110;
    game.requestProfileSave();
    game.profile().money = 240;
    game.requestProfileSave();
    Profile disk;
    CHECK(!disk.load(kProfile));
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    CHECK(ui.update(frame, kSize));
    CHECK(!game.profileDirty());
    CHECK(disk.load(kProfile) && disk.money == 240);
    game.profile().money = 320;
    CHECK(ui.update(frame, kSize));
    CHECK(disk.load(kProfile) && disk.money == 240);
}

TEST(alt_enter_restores_borderless_without_deploying) {
    Audio audio;
    Game game(audio, "assets", options(""));
    platform::GameLaunch launch;
    platform::GameUi ui(audio, game, launch);
    auto prefs = game.settings();
    prefs.displayMode = settings::DISPLAY_BORDERLESS;
    game.setSettings(prefs);
    platform::InputFrame frame;
    frame.focused = true;
    frame.down = {342, 257};
    frame.pressedCodes = {257};
    CHECK(ui.update(frame, kSize));
    CHECK(game.settings().displayMode == settings::DISPLAY_FULLSCREEN);
    CHECK(!ui.playing());
    CHECK(ui.update(frame, kSize));
    CHECK(game.settings().displayMode == settings::DISPLAY_BORDERLESS);
    CHECK(!ui.playing());
}

TEST(map_difficulty_click_applies_when_deploying) {
    Audio audio;
    Game game(audio, "assets", options(""));
    platform::GameLaunch launch;
    platform::GameUi ui(audio, game, launch);
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    frame.pointerX = 360;
    frame.pointerY = 553;
    frame.pressedCodes = {settings::kMouseBase};
    CHECK(ui.update(frame, kSize));
    CHECK(!ui.playing());
    frame.pointerY = 740;   // Deploy
    CHECK(ui.update(frame, kSize));
    frame.pressedCodes.clear();
    CHECK(ui.update(frame, kSize));   // finish the pending map load, if any
    CHECK(ui.playing());
    CHECK(game.difficultyLevel() == difficulty::VETERAN);
}

TEST(losing_focus_releases_a_held_utility_and_clears_held_movement) {
    Audio audio;
    Game game(audio, "assets", options(""));
    const auto launch = playLaunch();
    platform::GameUi ui(audio, game, launch);
    CHECK(ui.playing());

    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    frame.held.forward = true;
    CHECK(ui.update(frame, kSize));
    CHECK(GameTest::forward(game));

    game.utilityKey(1);
    game.pressTrigger();
    CHECK(GameTest::cooking(game));

    platform::InputFrame lost;   // what SdlInput reports on SDL_WINDOWEVENT_FOCUS_LOST
    lost.focused = false;
    lost.dt = 1.f / 60;
    lost.released[settings::ACT_FIRE] = true;
    CHECK(ui.update(lost, kSize));
    CHECK(!GameTest::cooking(game));
    CHECK(!GameTest::forward(game));
    CHECK(!ui.playing());   // focus loss pauses (#83)
}

// The Metal loop asks for the same music layers as the legacy loop (#558): the menu theme, then the mission score,
// held down under the pause menu and the backpack.
TEST(the_metal_ui_requests_menu_and_mission_music) {
    Audio audio;
    Game game(audio, "assets", options(""));
    platform::GameLaunch launch;
    platform::GameUi ui(audio, game, launch);
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    CHECK(ui.update(frame, kSize));
    CHECK(audio.musicTarget(music::MENU) > 0);
    CHECK(audio.musicTarget(music::EXPLORE) == 0);

    Audio playAudio;
    Game play(playAudio, "assets", options(""));
    const auto playing = playLaunch();
    platform::GameUi pui(playAudio, play, playing);
    CHECK(pui.update(frame, kSize));
    CHECK(pui.playing());
    const float full = playAudio.musicTarget(music::EXPLORE);
    CHECK(full > 0);
    CHECK(playAudio.musicTarget(music::MENU) == 0);
    platform::InputFrame esc = frame;
    esc.escapePressed = true;
    CHECK(pui.update(esc, kSize));
    CHECK(!pui.playing());
    const float paused = playAudio.musicTarget(music::EXPLORE);
    CHECK(paused > 0 && paused < full);

    Audio bagAudio;
    Game bagGame(bagAudio, "assets", options(""));
    platform::GameUi bui(bagAudio, bagGame, playing);
    platform::InputFrame bag = frame;
    bag.pressed[settings::ACT_INVENTORY] = true;
    CHECK(bui.update(bag, kSize));
    CHECK(!bui.playing());
    CHECK(bagAudio.musicTarget(music::EXPLORE) == paused);
}

// A backpack bound to a wheel step opens and closes from the wheel, like a key (#559).
TEST(a_wheel_bound_backpack_opens_and_closes_from_the_wheel) {
    Audio audio;
    Game game(audio, "assets", options(""));
    settings::Settings s = game.settings();
    s.rebind(settings::ACT_INVENTORY, settings::kWheelUp);
    game.setSettings(s);
    const auto launch = playLaunch();
    platform::GameUi ui(audio, game, launch);
    CHECK(ui.playing());
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    frame.wheel = 1;
    CHECK(ui.update(frame, kSize));
    CHECK(!ui.playing());   // opened
    platform::InputFrame idle;
    idle.focused = true;
    idle.dt = 0.5f;   // (past the wheel's repeat guard)
    CHECK(ui.update(idle, kSize));
    CHECK(ui.update(frame, kSize));
    CHECK(ui.playing());    // and closed again
}

// Killed after reaching a later section's checkpoint: the Metal debrief offers RETRY FROM CHECKPOINT like the legacy
// one, and Enter on it puts you back in play (#556).
TEST(the_metal_debrief_retries_from_the_checkpoint_after_a_death) {
    Audio audio;
    GameOptions o = options("");
    o.layout = 7;   // Border: three sections
    o.seed = 42;
    o.enemies = true;
    Game game(audio, "assets", o);
    const auto launch = playLaunch();
    platform::GameUi ui(audio, game, launch);
    GameTest::takeCheckpoint(game, 1);
    game.forceMissionEnd(false);
    CHECK(game.canRetryCheckpoint());
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    for (int i = 0; i < 100 && ui.playing(); ++i) CHECK(ui.update(frame, kSize));
    CHECK(!ui.playing());   // on the debrief
    for (int i = 0; i < 120; ++i) ui.update(frame, kSize);   // (let the report finish counting up)
    platform::InputFrame enter = frame;
    enter.pointerX = enter.pointerY = -100;
    enter.pressedCodes = {257};   // Enter
    CHECK(ui.update(enter, kSize));
    CHECK(ui.playing());
    CHECK(!game.playerDead());
}

// #843: after a loss with no checkpoint, Esc and a fire click with the pointer resting on MAIN MENU leave the report
// up, and Enter plays the map again.
TEST(one_key_never_throws_a_lost_run_away) {
    Audio audio;
    Game game(audio, "assets", options(""));
    const auto launch = playLaunch();
    platform::GameUi ui(audio, game, launch);
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    game.forceMissionEnd(false);
    for (int i = 0; i < 600 && ui.playing(); ++i) CHECK(ui.update(frame, kSize));
    CHECK(!ui.playing());   // on the debrief
    DebriefMenu probe;
    float px = -1, py = -1;
    for (int y = 0; y < kSize.logicalHeight && px < 0; y += 4) {
        for (int x = 0; x < kSize.logicalWidth && px < 0; x += 4) {
            const float sx = float(cfg::WIDTH) / kSize.logicalWidth, sy = float(cfg::HEIGHT) / kSize.logicalHeight;
            if (probe.itemAt(x * sx, y * sy) == 0) {
                px = float(x);
                py = float(y);
            }
        }
    }
    CHECK(px >= 0);
    frame.pointerX = px;
    frame.pointerY = py;
    for (int i = 0; i < 60; ++i) ui.update(frame, kSize);
    platform::InputFrame press = frame;
    press.pressedCodes = {256};   // Esc / pad B
    CHECK(ui.update(press, kSize));
    press.pressedCodes = {settings::kMouseBase};   // a click where the pointer already lies
    CHECK(ui.update(press, kSize));
    CHECK(!ui.playing());
    press.pressedCodes = {257};   // Enter: RETRY
    CHECK(ui.update(press, kSize));
    CHECK(ui.playing());
    CHECK(!game.playerDead());
}

// #873: past the map tab a controller's A clicks under the pointer; it is not ENTER, which would deploy.
TEST(a_pad_points_and_clicks_on_the_loadout_tab_instead_of_deploying) {
    Audio audio;
    Game game(audio, "assets", options(""));
    platform::GameLaunch launch;
    platform::GameUi ui(audio, game, launch);
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    frame.pointerX = frame.pointerY = 5;
    pad::State state;
    state.connected = true;
    auto step = [&] {
        pad::reader().next(state, frame.dt);
        CHECK(ui.update(frame, kSize));
    };
    step();
    state.button[pad::RB] = true;   // next tab: the loadout
    step();
    state.button[pad::RB] = false;
    step();
    CHECK(menuInput::padPointer);
    state.axis[pad::LEFT_X] = 1;
    for (int i = 0; i < 10; ++i) step();
    CHECK(menuInput::frame.pointerX > 50);
    state.axis[pad::LEFT_X] = 0;
    state.button[pad::FACE_A] = true;
    step();
    CHECK(!ui.playing());
    CHECK(menuInput::IsMouseButtonPressed(menuInput::MOUSE_BUTTON_LEFT));
    CHECK(!menuInput::IsKeyPressed(menuInput::KEY_ENTER));
    state.button[pad::FACE_A] = false;
    step();
    CHECK(!ui.playing());
    pad::reader() = pad::Reader();
    menuInput::padPointer = false;
}

// Third person: holding the orbit binding swings the camera, not the player (#557); without it the look turns him.
TEST(orbit_input_moves_the_third_person_camera_not_the_player) {
    Audio audio;
    Game game(audio, "assets", options(""));
    const auto launch = playLaunch();
    platform::GameUi ui(audio, game, launch);
    GameTest::thirdPerson(game);
    platform::InputFrame frame;
    frame.focused = true;
    frame.dt = 1.f / 60;
    frame.lookX = 100;
    frame.down.insert(game.settings().keys[settings::ACT_ORBIT]);
    const double yaw0 = GameTest::yaw(game);
    CHECK(ui.update(frame, kSize));
    CHECK(std::fabs(GameTest::yaw(game) - yaw0) < 1e-9);
    CHECK(GameTest::orbitYaw(game) != 0);
    platform::InputFrame look = frame;
    look.down.clear();
    CHECK(ui.update(look, kSize));
    CHECK(GameTest::yaw(game) != yaw0);
}

int main(int argc, char** argv) {
    return test::runTests(argc, argv);
}
