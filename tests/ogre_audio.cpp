// Real-time listening sequence using the same Game, GameUi and audio device as Metal.
#include "platform/ogre/GameUi.h"
#include "ui/MenuInput.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>

struct GameTest {
    static void shot(Game& g, double pan, double distance, bool throughWall) {
        const auto source = g.player;
        for (int i = 0; i < 360; ++i) {
            const double a = i * cfg::kPi / 180;
            const double x = source.x + distance * std::cos(a), y = source.y + distance * std::sin(a);
            int walls = 0, doors = 0;
            g.occluders(x, y, source.x, source.y, walls, doors);
            if (!g.isFree(x, y, 20) || bool(walls + doors) != throughWall) continue;
            g.player.x = x;
            g.player.y = y;
            g.player.angle = std::atan2(source.y - y, source.x - x) - pan * cfg::kPi / 2;
            g.playAt(g.sfx.rifle, source.x, source.y, .65, 2200);
            g.player = source;
            return;
        }
        throw std::runtime_error("Could not place positional sound");
    }
    static void feedback(Game& g) { g.clickSound(); }
    static void voice(Game& g, bool radio) {
        Enemy e(g.player.x, g.player.y, g.rand);
        e.id = radio ? 2 : 1;
        if (radio) {
            g.voiceGlobalCd = 0;
            g.radioChatter(e, Voice::CoverMe);
        } else {
            g.enemyVoice(e, Voice::Hold, true);
        }
    }
};

int main() {
    Audio audio;
    audio.init("assets");
    GameOptions opts;
    opts.layout = 3;
    opts.seed = 7;
    opts.env = {0, env::CLEAR};
    opts.enemies = opts.traffic = false;
    Game game(audio, "assets", opts);
    if (!audio.hasGunshot() || audio.missingSamples()) return 1;
    platform::GameLaunch launch;
    launch.screenshotPath = "fixture"; // start on the play screen with isolated saves
    platform::GameUi ui(audio, game, launch);
    const auto start = std::chrono::steady_clock::now();
    auto cue = [&](const char* name) {
        std::printf("%6.3f %s\n", std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count(), name);
        std::fflush(stdout);
    };
    auto hold = [&](int ms) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        do {
            audio.update();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        } while (std::chrono::steady_clock::now() < until);
    };
    auto key = [&](int code) {
        platform::InputFrame frame;
        frame.focused = true;
        frame.escapePressed = code == menuInput::KEY_ESCAPE;
        frame.pressedCodes.push_back(code);
        return ui.update(frame, {cfg::WIDTH, cfg::HEIGHT, cfg::WIDTH, cfg::HEIGHT});
    };
    game.moveTo(4020, 4380);
    cue("left"); GameTest::shot(game, -1, 220, false); hold(950);
    cue("right"); GameTest::shot(game, 1, 220, false); hold(950);
    cue("far left"); GameTest::shot(game, -1, 850, false); hold(950);
    cue("muffled left"); GameTest::shot(game, -1, 220, true); hold(950);
    cue("UI click"); GameTest::feedback(game); hold(400);
    cue("spoken Hold"); GameTest::voice(game, false); hold(1100);
    cue("radio Cover me"); GameTest::voice(game, true); hold(1400);
    game.setEnvChoice({0, env::RAIN});
    game.newLevel(3);
    cue("rain"); hold(600);
    key(menuInput::KEY_ESCAPE);
    if (ui.playing()) return 2;
    cue("pause through the recorded loop boundary"); hold(22500);
    game.setEnvChoice({0, env::CLEAR});
    key(menuInput::KEY_DOWN);
    key(menuInput::KEY_ENTER);
    if (!ui.playing()) return 3;
    cue("restart in clear weather"); hold(600);
    game.setEnvChoice({0, env::RAIN});
    game.newLevel(1);
    cue("Warehouse rain"); hold(600);
    game.setEnvChoice({0, env::CLEAR});
    game.newLevel(0);
    cue("Compound clear"); hold(500);
}
