# FPS Game (C++17 + raylib)
#
#   make            build build/fpsgame
#   make run        build and launch
#   make test       build and run the headless test suite
#   make clean      remove build/
#
# macOS: brew install raylib      (linked statically)
# Linux: install raylib so that `pkg-config raylib` works

TARGET := build/fpsgame
SRCS   := $(shell find src -name '*.cpp')
OBJS   := $(SRCS:src/%.cpp=build/obj/%.o)
DEPS   := $(OBJS:.o=.d)

TEST_TARGET := build/tests
TEST_SRCS   := $(shell find tests -name '*.cpp' 2>/dev/null)
TEST_OBJS   := $(TEST_SRCS:tests/%.cpp=build/obj/tests/%.o)
LIB_OBJS    := $(filter-out build/obj/main.o,$(OBJS))
DEPS        += $(TEST_OBJS:.o=.d)
DEPS        += $(patsubst tools/%.cpp,build/obj/tools/%.d,$(wildcard tools/*.cpp))   # the viewers follow header changes too

CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -MMD -MP
CPPFLAGS += -Isrc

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

ifeq ($(filter clean,$(MAKECMDGOALS)),)
  ifeq ($(RAYLIB_FOUND),)
    $(error raylib not found. macOS: brew install raylib | Linux: install raylib + pkg-config)
  endif
endif

.DEFAULT_GOAL := all
.PHONY: all run test gunview soldierview lensview clean

# Offline model viewer: build/gunview <dir> [weapon ids] writes PNGs of the 3D guns.
GUNVIEW := build/gunview
$(GUNVIEW): build/obj/tools/gunview.o $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

build/obj/tools/%.o: tools/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

gunview: $(GUNVIEW)

# Offline lens preview: build/lensview out.png [options] runs a CPU-drawn frame through a copy of the lens shader.
LENSVIEW := build/lensview
$(LENSVIEW): build/obj/tools/lensview.o $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)
lensview: $(LENSVIEW)

# Offline animation sheet: build/soldierview out.png [yaw] renders walk, run and idle poses of the soldier.
SOLDIERVIEW := build/soldierview
$(SOLDIERVIEW): build/obj/tools/soldierview.o $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

soldierview: $(SOLDIERVIEW)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

build/obj/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(TEST_TARGET): $(LIB_OBJS) $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

build/obj/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

test: $(TEST_TARGET)
	./$(TEST_TARGET)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build

-include $(DEPS)
