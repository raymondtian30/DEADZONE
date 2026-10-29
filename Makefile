# FPS Game (C++17 + raylib)
#
#   make            build build/fpsgame
#   make run        build and launch
#   make clean      remove build/
#
# macOS: brew install raylib      (linked statically)
# Linux: install raylib so that `pkg-config raylib` works

TARGET := build/fpsgame
SRCS   := $(shell find src -name '*.cpp')
OBJS   := $(SRCS:src/%.cpp=build/obj/%.o)
DEPS   := $(OBJS:.o=.d)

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

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

build/obj/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build

-include $(DEPS)
