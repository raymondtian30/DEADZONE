# R11 matched capture

Compared the native game immediately before and after the R09 extraction (dcdbbc0 and d9dba2a) on the same Apple M3. Both binaries were built with `make -j6 build/fpsgame` in the same checkout and copied to the artifact directory before running. The host was on battery with Low Power Mode off. This is a local comparison of one scene. A10's mains-powered 108-case acceptance measurement remains separate.

From the repository root, with `out=build/ogre-baseline/R11`, the commands were

```sh
make test > "$out/test.log" 2>&1
"$out/$side" --screenshot "$out/$side-$run.png" --layout 0 --seed 1 \
  --center --yaw 0.6 --pitch 0 --time 0 --weather 0 --frames 240 \
  --fixed-step --perf > "$out/$side-$run.log" 2>&1
```

The capture script waits for the suite to pass, then runs five pairs with ten idle seconds before each launch. Odd pairs run before then after, even pairs reverse the order. Each log should contain frame times 31–240. The script, binaries, suite log, ten raw logs and ten PNGs live under the artifact directory. R12 inspects these outputs.
