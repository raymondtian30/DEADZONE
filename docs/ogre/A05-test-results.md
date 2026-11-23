# A05 · Native build and test results

The forced native rebuild and the unfiltered `make -j4 test` each exited 0 on
the Apple M3 at source revision `e423eba`. The suite ran **427 tests**. All 427
passed, with **2,124,517 checks and zero failures**. Each test start had one
matching pass result. This run exposed no pre-existing failing tests.

The game compiler emitted five warnings about unused variables or parameters
in Menus.cpp, GameHud.cpp, GameWorld.cpp and GameActorRender.cpp. The test
compiler emitted three warnings in test_main.cpp, including a C++20 extension
for capturing structured bindings under C++17 and two unused variables.

The counts come from the terminal summary and per-test status lines in
`build/ogre-baseline/e423eba/native-tests.log`. This run exercised the headless
suite. [Build commands and full local log paths](A04-native-run.md)
