"""Run in the scratch root after copying the versioned p00 inputs into p00/."""
from pathlib import Path

src = Path("s25/main.mm").read_text()
src = src.replace("class CloseListener", '#include "standins.h"\nclass CloseListener')
anchor = "        camera->setPosition(eye);"
assert src.count(anchor) == 1
src = src.replace(anchor, """
        std::vector<SceneNode*> actors;
        SceneNode* weapon = nullptr;
        const Vector3 forward(std::cos(.6),0,-std::sin(.6));
        const Vector3 right = forward.crossProduct(Vector3::UNIT_Y);
        for (int arg = 1; arg < argc; ++arg) {
            const std::string mode = argv[arg];
            if (mode == "actors") {
                pbs->createDatablock("actor", "actor", HlmsMacroblock(), HlmsBlendblock(), {});
                for (int i = 0; i < 8; ++i) {
                    Vector3 base = eye + forward*(210 + 85*(i/4)) + right*((i%4 - 1.5f)*70 + 20*(i/4));
                    base.y = 0;
                    actors.push_back(standin(scene,"p00/actor.bin","actor",base,true));
                }
            }
            if (mode == "rifle") {
                pbs->createDatablock("rifle", "rifle", HlmsMacroblock(), HlmsBlendblock(), {});
                weapon = standin(scene,"p00/rifle.bin","rifle",eye + forward*52 + right*12 - Vector3::UNIT_Y*10,false);
                weapon->setOrientation(Vector3::NEGATIVE_UNIT_Z.getRotationTo(forward));
            }
        }
""" + anchor)
anchor = "            id<MTLCommandBuffer> frameBuffer"
src = src.replace(anchor, """            for (auto* actor : actors)
                actor->setOrientation(Quaternion(Radian(.12f*std::sin(index*.07f)),Vector3::UNIT_Y));
            if (weapon) weapon->setPosition(eye + forward*52 + right*12 - Vector3::UNIT_Y*(10+.4f*std::sin(index*.08f)));
""" + anchor)
Path("p00/main.mm").write_text(src)
build = Path("s25/build.sh").read_text().replace("s25/main.mm", "-Is25 p00/main.mm").replace("s25/s25-window", "p00/benchmark")
Path("p00/build.sh").write_text(build)
