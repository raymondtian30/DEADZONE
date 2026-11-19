# P00 scratch fixture

Start with the pinned S25 scratch root, map snapshot, shader pieces and checker texture described in the parent README. Copy this directory there as p00. Run these commands in the scratch root with the current game checkout supplied as GAME_REPO.

```sh
python3 -m venv p00/venv
p00/venv/bin/pip install trimesh==5.2.1 numpy==2.5.5
p00/venv/bin/python p00/export.py "$GAME_REPO"
python3 p00/prepare.py
bash p00/build.sh
caffeinate -di bash p00/run.sh p00/measured
python3 p00/summarize.py p00/measured
```

The baseline uses S25 combined with serial command-buffer waits. Three interleaved sets exercise baseline, actors only, rifle only and both. Each launch gets 45 seconds idle, 30 warm-up frames and 210 measured frames. Compare each combined-load median with the 16.7 ms P2 frame allowance and report the remaining time, all tails and the range. A single-scene GPU checkpoint cannot establish full-game frame time across 108 cases.

Eight rigid, moving copies of the shipped soldier bind mesh cast shadows. One camera-relative rifle comprises the M4A1 receiver, magazine, sights and trigger. Simple PBS materials stand in for production shading. Skeletal blending, weapon animation, a separate viewmodel pass, UI, post and audio remain outside the fixture.
