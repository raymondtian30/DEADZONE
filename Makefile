# FPS Game (C++17 + raylib)
#
#   make            build build/fpsgame
#   make run        build and launch
#   make test       build and run the headless test suite
#   make clean      remove build/
#   make web        browser build in build/web/ (needs emscripten: brew install emscripten)
#
# macOS: brew install raylib      (linked statically)
# Linux: install raylib so that `pkg-config raylib` works

TARGET := build/fpsgame
# Explicit membership keeps future platform and renderer sources out of legacy builds.
SIM_SRCS := $(addprefix src/,$(addsuffix .cpp, \
    ai/Awareness ai/NavGrid ai/SoundModel \
    core/Injury core/Lens core/Profile core/Ragdoll core/Settings \
    world/MapGenerator world/MapGeneratorLarge world/MapGeneratorOutside \
    game/GameActors game/GameCombat game/GameFloors game/GameFx game/GameHeli \
    game/GameInit game/GameInjury game/GameLevels game/GameLights game/GameNav \
    game/GameNavigation game/GameSound game/GameStages game/GameTraffic game/GameWorld \
    game/GameView game/GameViewmodel game/SoldierLooks))
MESH_SRCS := $(addprefix src/,$(addsuffix .cpp, \
    game/GameWorld3D game/SoldierModel gfx/AttachModels gfx/GltfLoader gfx/GunModels \
    gfx/Model3D gfx/Raster3D gfx/SoldierGpu gfx/WorldMesh gfx/WorldModel))
AUDIO_SRCS := src/audio/Audio.cpp
RENDER_SRCS := $(addprefix src/,$(addsuffix .cpp, \
    game/GameActorRender game/GameAmmoCheck game/GameGunRender game/GameHeliRender \
    game/GameHud game/GameNavigationRender game/GameOverlays game/GameScene \
    game/GameStagesRender game/GameWorldGpu gfx/Canvas gfx/CanvasTransform gfx/CanvasShapes gfx/LensPass gfx/PixelImage gfx/World3D))
UI_SRCS := src/ui/Menus.cpp src/ui/InventoryScreen.cpp
MINI_OBJS := build/audio/Audio.o build/audio/MiniDevice.o
HEADLESS_SRCS := $(SIM_SRCS) $(MESH_SRCS)
HEADLESS_OBJS := $(HEADLESS_SRCS:src/%.cpp=build/obj/%.o) $(MINI_OBJS)
LEGACY_LIB_SRCS := $(HEADLESS_SRCS) $(AUDIO_SRCS) $(RENDER_SRCS) $(UI_SRCS)
LEGACY_SRCS := src/main.cpp src/platform/GameLaunch.cpp $(LEGACY_LIB_SRCS)
LIB_OBJS := $(LEGACY_LIB_SRCS:src/%.cpp=build/obj/%.o)
OBJS := $(LEGACY_SRCS:src/%.cpp=build/obj/%.o)
TEST_TARGET := build/tests
TEST_OBJS := build/obj/tests/test_main.o
SOUND_TEST_TARGET := build/soundtests
SOUND_TEST_OBJ := build/obj/tests/sound_main.o
UI_TEST_TARGET := build/uitests
UI_TEST_OBJS := build/obj/tests/ui_main.o
VIEWER_OBJS := $(addprefix build/obj/tools/,gunview.o lensview.o soldierview.o)
DEPS := build/obj/tests/mesh_reference.d $(OBJS:.o=.d) $(TEST_OBJS:.o=.d) $(UI_TEST_OBJS:.o=.d) $(SOUND_TEST_OBJ:.o=.d) $(VIEWER_OBJS:.o=.d)

CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -MMD -MP
CPPFLAGS += -Isrc

# Only goals that build native code need the host raylib installation.
NATIVE_GOALS := ogre-canvas-test all run test gunview lensview soldierview $(TARGET) $(UI_TEST_TARGET) $(SOUND_TEST_TARGET) \
                build/gunview build/lensview build/soldierview build/obj/%
ifneq ($(filter $(NATIVE_GOALS),$(or $(MAKECMDGOALS),all)),)
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  RAYLIB_PREFIX ?= $(shell brew --prefix raylib 2>/dev/null)
  CPPFLAGS += -I$(RAYLIB_PREFIX)/include
  LDLIBS   += $(RAYLIB_PREFIX)/lib/libraylib.a \
              -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -framework QuartzCore \
              -framework CoreAudio -framework AudioToolbox
  RAYLIB_FOUND := $(wildcard $(RAYLIB_PREFIX)/include/raylib.h)
else
  CPPFLAGS += $(shell pkg-config --cflags raylib 2>/dev/null)
  LDLIBS   += $(shell pkg-config --libs raylib 2>/dev/null) -lGL -lm -lpthread -ldl
  RAYLIB_FOUND := $(shell pkg-config --exists raylib 2>/dev/null && echo yes)
endif

  ifeq ($(RAYLIB_FOUND),)
    $(error raylib not found. macOS: brew install raylib | Linux: install raylib + pkg-config)
  endif
endif

# The simulation and the optional Metal executable use miniaudio directly.
ifeq ($(shell uname -s),Darwin)
  MINI_LIBS := -framework CoreAudio -framework AudioToolbox -framework CoreFoundation
else
  MINI_LIBS := -lpthread -ldl -lm
endif
MINI_HEADERS := build/audio-deps/miniaudio.h build/audio-deps/stb_vorbis.c
$(MINI_HEADERS): build/audio-deps/%: tools/audio-dependency.sh
	sh $< $* $@

build/audio/%.o: src/audio/%.cpp $(MINI_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -Isrc -Ibuild/audio-deps $(CXXFLAGS) -DDEADZONE_MINIAUDIO -c $< -o $@
-include $(MINI_OBJS:.o=.d)

.PHONY: ogre-gl miniaudio-test
miniaudio-test: $(MINI_OBJS)
	$(CXX) -std=c++17 -Isrc -Ibuild/audio-deps tests/miniaudio_playback.cpp $^ $(MINI_LIBS) -o build/miniaudio-playback
	build/miniaudio-playback

.DEFAULT_GOAL := all
.PHONY: all run test gunview soldierview lensview clean web web-serve

# Offline model viewer: build/gunview <dir> [weapon ids] writes PNGs of the 3D guns.
GUNVIEW := build/gunview
$(GUNVIEW): build/obj/tools/gunview.o $(LIB_OBJS) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(filter %.o,$^) $(LDLIBS)

build/obj/tools/%.o: tools/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

gunview: $(GUNVIEW)

# Offline lens preview: build/lensview out.png [options] runs a CPU-drawn frame through a copy of the lens shader.
LENSVIEW := build/lensview
$(LENSVIEW): build/obj/tools/lensview.o $(LIB_OBJS) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(filter %.o,$^) $(LDLIBS)
lensview: $(LENSVIEW)

# Offline animation sheet: build/soldierview out.png [yaw] renders walk, run and idle poses of the soldier.
SOLDIERVIEW := build/soldierview
$(SOLDIERVIEW): build/obj/tools/soldierview.o $(LIB_OBJS) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(filter %.o,$^) $(LDLIBS)

soldierview: $(SOLDIERVIEW)

all: $(TARGET)

$(TARGET): $(OBJS) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

build/obj/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(TEST_TARGET): $(HEADLESS_OBJS) $(TEST_OBJS) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(filter %.o,$^) $(MINI_LIBS)

$(UI_TEST_TARGET): build/obj/platform/GameLaunch.o $(LIB_OBJS) $(UI_TEST_OBJS) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(filter %.o,$^) $(LDLIBS)

# File decoding needs raylib's WAV codec and no game objects, window or audio device.
$(SOUND_TEST_TARGET): $(SOUND_TEST_OBJ) Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(SOUND_TEST_OBJ) $(LDLIBS)

build/obj/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build/mesh_reference: $(HEADLESS_OBJS) build/obj/tests/mesh_reference.o Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(filter %.o,$^) $(MINI_LIBS)

# Raw mesh bits and generated map counts depend on libm, RNG implementation and compiler flags.
# Other builds can set MESH_REFERENCE to a manifest captured with their own toolchain.
# The gate compares make-time flags: objects are not rebuilt when only CXXFLAGS change, so run `make clean` before
# a manifest check with different flags.
# tools/mesh_reference_compare.sh is the toolchain-agnostic check: it diffs against the pre-R09 sources
# (dcdbbc0) built with the current toolchain.
ifneq ($(filter test,$(MAKECMDGOALS)),)
MESH_HOST := $(shell uname -srm) / $(shell $(CXX) --version | head -1)
R08_HOST := Darwin 25.6.0 arm64 / Apple clang version 21.0.0 (clang-2100.1.1.101)
R08_FLAGS := -O2 -std=c++17 -Wall -Wextra -MMD -MP -Isrc -I$(RAYLIB_PREFIX)/include
ifeq ($(MESH_HOST) $(CXXFLAGS) $(CPPFLAGS),$(R08_HOST) $(R08_FLAGS))
MESH_REFERENCE ?= docs/ogre/R08-mesh-reference.txt
endif
endif

# The suites run first so a manifest mismatch never hides their results. Gate R and P runs set
# MESH_REFERENCE_REQUIRED=1, which turns a skipped comparison (no manifest for this toolchain) into a failure.
test: $(TEST_TARGET) $(UI_TEST_TARGET) $(SOUND_TEST_TARGET) build/mesh_reference
	./$(TEST_TARGET)
	./$(UI_TEST_TARGET)
	./$(SOUND_TEST_TARGET)
	python3 tools/ogre_capture.py --self-test
	./build/mesh_reference > build/mesh-reference.txt
	./build/mesh_reference --reverse | sort -n -s -k1,1 > build/mesh-reference-reverse.txt
	sort -n -s -k1,1 build/mesh-reference.txt | diff -u - build/mesh-reference-reverse.txt
	./build/mesh_reference --triangles 5 --max 500000 > build/mesh-triangles.txt
ifneq ($(strip $(MESH_REFERENCE)),)
	diff -u "$(MESH_REFERENCE)" build/mesh-reference.txt
else ifneq ($(strip $(MESH_REFERENCE_REQUIRED)),)
	@echo "No mesh manifest for this toolchain ($(MESH_HOST)) and MESH_REFERENCE_REQUIRED is set." >&2
	@exit 1
else
	@echo "Mesh invariants passed. Set MESH_REFERENCE to compare this toolchain's exact manifest."
endif

run: $(TARGET)
	./$(TARGET)

# Browser build (WebAssembly + WebGL2) for static hosting: build/web/index.html, .js, .wasm, .data.
# raylib is fetched and built for the web once into build/web-deps/.
WEB_RAYLIB_VER := 6.2
WEB_RAYLIB     := build/web-deps/raylib-$(WEB_RAYLIB_VER)/src
WEB_RAYLIB_LIB := $(WEB_RAYLIB)/libraylib.web.a
WEB_OBJS       := $(LEGACY_SRCS:src/%.cpp=build/web/obj/%.o)
WEB_CXXFLAGS   := -O2 -std=c++17 -MMD -MP -Isrc -I$(WEB_RAYLIB) -DPLATFORM_WEB
WEB_LDFLAGS    := -sUSE_GLFW=3 -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=2 -sFULL_ES3=1 -sASYNCIFY \
                  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456 -sSTACK_SIZE=8388608 \
                  -sEXPORTED_RUNTIME_METHODS=ccall -sFORCE_FILESYSTEM=1 \
                  --preload-file assets@/assets --shell-file web/shell.html
DEPS += $(WEB_OBJS:.o=.d)

$(WEB_RAYLIB_LIB):
	@mkdir -p build/web-deps
	curl -sfL https://github.com/raysan5/raylib/archive/refs/tags/$(WEB_RAYLIB_VER).tar.gz | tar xz -C build/web-deps
	cd $(WEB_RAYLIB) && emmake make PLATFORM=PLATFORM_WEB GRAPHICS=GRAPHICS_API_OPENGL_ES3 -j8

build/web/obj/%.o: src/%.cpp | $(WEB_RAYLIB_LIB)
	@mkdir -p $(dir $@)
	em++ $(WEB_CXXFLAGS) -c $< -o $@

build/web/index.html: $(WEB_OBJS) $(WEB_RAYLIB_LIB) web/shell.html Makefile
	em++ -O2 -o $@ $(WEB_OBJS) $(WEB_RAYLIB_LIB) $(WEB_LDFLAGS)
	cp web/vercel.json build/web/vercel.json

web: build/web/index.html

web-serve: web
	cd build/web && python3 -m http.server 8080

clean:
	rm -rf build

-include $(DEPS)

# Optional macOS Metal executable. Only this recipe inspects the OGRE SDK.
.PHONY: ogre
OGRE_GAME_SRCS := $(SIM_SRCS) $(MESH_SRCS) $(UI_SRCS) \
    $(addprefix src/game/,GameHud.cpp GameGunRender.cpp GameScene.cpp GameActorRender.cpp GameOverlays.cpp GameStagesRender.cpp GameAmmoCheck.cpp GameNavigationRender.cpp) \
    src/platform/GameLaunch.cpp src/platform/ogre/GameUi.cpp
OGRE_GAME_OBJS := $(OGRE_GAME_SRCS:src/%.cpp=build/ogre-obj/%.o)
-include $(OGRE_GAME_OBJS:.o=.d)
build/ogre-obj/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DDEADZONE_METAL_CANVAS -c $< -o $@

ogre: $(OGRE_GAME_OBJS) $(MINI_OBJS)
	@bash tools/build_ogre.sh $(OGRE_GAME_OBJS) $(MINI_OBJS) $(MINI_LIBS)

# Audible production simulation and menu-transition fixture on the hardware device.
.PHONY: ogre-audio-test
# F06: the world fixtures on OGRE-Next GL3Plus (the Linux backend's GLSL), on this Mac. Needs OGRE_GL_BUILD.
ogre-gl: $(OGRE_GAME_OBJS) $(MINI_OBJS)
	@python3 tools/ogre_glsl_pieces.py --check
	@bash tools/build_ogre_gl.sh $(OGRE_GAME_OBJS) $(MINI_OBJS) $(MINI_LIBS)

ogre-audio-test: $(OGRE_GAME_OBJS) $(MINI_OBJS)
	$(CXX) -std=c++17 -Isrc -DDEADZONE_METAL_CANVAS -Wl,-dead_strip tests/ogre_audio.cpp $^ $(MINI_LIBS) -o build/ogre-audio-test
	build/ogre-audio-test

# Headless GameUi lifetime checks: profile save on teardown and focus-loss release (P17).
.PHONY: ogre-ui-test
ogre-ui-test: $(OGRE_GAME_OBJS) $(MINI_OBJS)
	$(CXX) -std=c++17 -Isrc -Itests -DDEADZONE_METAL_CANVAS -Wl,-dead_strip tests/ogre_ui.cpp $^ $(MINI_LIBS) -o build/ogre-ui-test
	build/ogre-ui-test

# Exercise SDL events with the real simulation, using the silent headless audio path.
.PHONY: ogre-input-test
ogre-input-test: $(HEADLESS_OBJS)
	@set -e; prefix=$$(sdl2-config --prefix); \
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I"$$prefix/include" tests/ogre_input.cpp \
	    src/platform/ogre/SdlInput.cpp $(HEADLESS_OBJS) -L"$$prefix/lib" -lSDL2 $(MINI_LIBS) \
	    -o build/ogre-input-test
	./build/ogre-input-test

.PHONY: ogre-images-test
ogre-images-test:
	@: "$${OGRE_SOURCE:?Set OGRE_SOURCE to the pinned OGRE-Next checkout}"
	@mkdir -p build
	$(CXX) -std=c++17 -Isrc -I"$$OGRE_SOURCE/OgreMain/src/stbi" tests/ogre_images.cpp \
	    src/platform/ogre/StbImages.cpp -o build/ogre-images-test
	./build/ogre-images-test build/ogre-images-test.png

# Display-backed pixel and font comparisons against the legacy Canvas.
CANVAS_PYTHON ?= python3
.PHONY: ogre-canvas-test
ogre-canvas-test: ogre $(addprefix build/obj/gfx/,Canvas.o CanvasShapes.o CanvasTransform.o LensPass.o) build/obj/core/Lens.o
	@deps=$$(sed -n 's/^OGRE_DEPENDENCIES_DIR:PATH=//p' "$$OGRE_BUILD/CMakeCache.txt"); \
	$(CXX) $(CPPFLAGS) -std=c++17 -I"$$deps/include/imgui" tests/ogre_fonts.cpp src/platform/ogre/StbFonts.cpp \
	    $(LDLIBS) -o build/ogre-fonts-test
	build/ogre-fonts-test
	$(CXX) $(CPPFLAGS) -std=c++17 tests/ogre_text_reference.cpp $(filter %.o,$^) $(LDLIBS) -o build/ogre-text-reference
	@for mode in state shapes text text-1x; do build/fpsgame-ogre --canvas-$$mode build/canvas-$$mode.png || exit 1; done
	@dpi=$$($(CANVAS_PYTHON) -c 'from PIL import Image; print(Image.open("build/canvas-text.png").width // 1200)'); \
	build/ogre-text-reference "$$dpi" build/canvas-reference.png
	build/ogre-text-reference 1 build/canvas-reference-1x.png
	$(CANVAS_PYTHON) tests/check_ogre_canvas.py build/canvas-state.png build/canvas-shapes.png \
	    build/canvas-text.png build/canvas-reference.png build/canvas-text-1x.png build/canvas-reference-1x.png
