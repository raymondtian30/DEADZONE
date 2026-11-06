#pragma once

// Frame-section timing for the --perf screenshot report: PERF_SCOPE("name") adds the time spent in the
// enclosing block to a named running total. Totals are only gathered while perf::enabled() is set, so the
// cost in normal play is one branch per scope. Not thread safe: use it on the main thread only.

#include <chrono>
#include <cstdio>
#include <cstring>

namespace perf {

struct Slot {
    const char* name = nullptr;
    double ms = 0;
    long calls = 0;
};

inline constexpr int kMaxSlots = 48;

inline Slot* slots() {
    static Slot s[kMaxSlots];
    return s;
}

inline bool& enabled() {
    static bool on = false;
    return on;
}

inline Slot* slot(const char* name) {
    Slot* s = slots();
    for (int i = 0; i < kMaxSlots; i++) {
        if (s[i].name == nullptr) {
            s[i].name = name;
            return &s[i];
        }
        if (s[i].name == name || std::strcmp(s[i].name, name) == 0) {
            return &s[i];
        }
    }
    return &s[kMaxSlots - 1];
}

inline void reset() {
    Slot* s = slots();
    for (int i = 0; i < kMaxSlots; i++) {
        s[i] = Slot();
    }
}

// Average milliseconds per frame of each section, in first-seen order.
inline void report(int frames) {
    if (frames <= 0) {
        return;
    }
    const Slot* s = slots();
    for (int i = 0; i < kMaxSlots && s[i].name; i++) {
        std::printf("  %-28s %8.3f ms/frame\n", s[i].name, s[i].ms / frames);
    }
}

// Adds a measured amount (for example a GPU timer result) to a named total.
inline void add(const char* name, double ms) {
    if (enabled()) {
        Slot* s = slot(name);
        s->ms += ms;
        s->calls++;
    }
}

class Scope {
public:
    explicit Scope(const char* name) : name_(enabled() ? name : nullptr) {
        if (name_) {
            t0_ = std::chrono::steady_clock::now();
        }
    }
    ~Scope() {
        if (name_) {
            Slot* s = slot(name_);
            s->ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0_).count();
            s->calls++;
        }
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    const char* name_;
    std::chrono::steady_clock::time_point t0_;
};

} // namespace perf

#define PERF_CAT2(a, b) a##b
#define PERF_CAT(a, b) PERF_CAT2(a, b)
#define PERF_SCOPE(name) ::perf::Scope PERF_CAT(perfScope_, __LINE__)(name)
