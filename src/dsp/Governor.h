// CPU safety valve: lowers the voice limit when the audio callback takes too much of its time, raises it again when there is room.
#pragma once
#include <algorithm>

namespace fmvst {
class Governor {
public:
    explicit Governor(int maximum = 256, int minimum = 128) : top(maximum), bottom(minimum), cap(maximum) {}
    // busy and block in seconds (time spent rendering, length of the block). Returns the limit to use for the next block.
    int update(double busy, double block) {
        if (block <= 0) return cap;
        const double now = busy / block;
        load += (now - load) * .15;                              // smoothed load, 0..1 = share of the real-time budget
        // Only a long run of blocks that are close to the deadline counts: one hiccup of the system must never cost notes.
        if (load > .9) ++over; else over = std::max(0, over - 2);
        if (load < .7) ++calm; else calm = 0;
        if (over >= 60) {                                        // sustained pressure: shed an eighth of the voices, never below the floor
            cap = std::max(bottom, cap * 7 / 8); over = 0; calm = 0;
        } else if (calm >= 100 && cap < top) {                   // room again: win them back quickly
            cap = std::min(top, cap + 32); calm = 0;
        }
        return cap;
    }
    double loadNow() const { return load; }
    int limit() const { return cap; }
    void reset() { cap = top; load = 0; over = calm = 0; }
private:
    int top, bottom, cap;
    double load = 0;
    int over = 0, calm = 0;
};
} // namespace fmvst
