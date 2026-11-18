# A04 · Native baseline run

On November 17, 2026, the Apple M3 baseline checkout at `e423eba` rebuilt the
native game and launched the unfiltered test target. Run from the repo root:

```sh
out=build/ogre-baseline/e423eba
mkdir -p "$out"
make -B -j4 > "$out/native-build.log" 2>&1 &&
  make -j4 test > "$out/native-tests.log" 2>&1
```

The game build exited 0 and linked `build/fpsgame`. The test target reuses its
freshly compiled game objects and writes compiler output and test results to
`native-tests.log`. Both full logs are in the local build directory above.
