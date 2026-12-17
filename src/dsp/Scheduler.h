// Hands the events of a song to the audio blocks. Plain C++ so that the timing can be tested without a host.
#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>

namespace fmvst {
class Scheduler {
public:
    void load(std::vector<double> sortedSeconds) {
        times = std::move(sortedSeconds);
        end = times.empty() ? 0 : times.back();
        rewind();
    }
    void rewind() { pos = 0; next = 0; }
    size_t size() const { return times.size(); }
    double seconds(double rate) const { return (double)pos / rate; }
    double length() const { return end; }
    // One audio block of `total` samples. emit(index, offsetInBlock) is called for every event that falls inside it, in order,
    // so that no event is ever skipped or played twice. Returns false once the song is over (tails included).
    template <class F> bool advance(int total, double rate, F&& emit) {
        const double t0 = (double)pos / rate, t1 = (double)(pos + total) / rate;
        for (; next < times.size() && times[next] < t1; ++next) {
            const int offset = (int)std::clamp((times[next] - t0) * rate, 0.0, (double)(total - 1));   // an event that is late still plays, at the start
            emit(next, offset);
        }
        pos += total;
        return !(next >= times.size() && t1 > end + .5);
    }
private:
    std::vector<double> times;
    double end = 0;
    long long pos = 0;
    size_t next = 0;
};
} // namespace fmvst
