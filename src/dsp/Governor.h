// CPU safety valve: lowers the voice limit when the audio callback takes too much of its time, raises it again when there is room.
#pragma once
#include <algorithm>

namespace fmvst {
class Governor {
public:
    explicit Governor(int maximum = 256, int minimum = 32) : top(maximum), bottom(minimum), cap(maximum) {}
    // busy and block in seconds (time spent rendering, length of the block). Returns the limit to use for the next block.
    int update(double busy, double block) {
        if (block <= 0) return cap;
        const double now = busy / block;
        load += (now - load) * .15;                              // smoothed load, 0..1 = share of the real-time budget
        if (now > .92) { over += 4; }                            // a single block that nearly missed its deadline counts a lot
        else if (load > .78) ++over;
        else over = std::max(0, over - 1);
        if (load < .5) ++calm; else calm = 0;
        if (over >= 8) {                                         // sustained pressure: shed a quarter of the voices
            cap = std::max(bottom, cap * 3 / 4); over = 0; calm = 0;
        } else if (calm >= 400 && cap < top) {                   // plenty of room for a while: win some back
            cap = std::min(top, cap + 16); calm = 0;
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
