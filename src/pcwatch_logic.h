#pragma once
// The watcher's decisions, free of Windows calls so test/pcperf_test.cpp can feed them readings.
#include <algorithm>
#include <deque>
#include <vector>

// Something other than the game is downloading: over 1.5 MB/s for three readings in a row (15 s),
// not counting what the game itself receives (server packs, chunks). Then quiet for ten minutes.
class DownloadDetector {
public:
    // bytes per second on the network cards / by the game itself; seconds since the last reading
    bool feed(double total, double game, double dt) {
        quiet_ = std::max(0.0, quiet_ - dt);
        bool busy = total - game > 1.5e6 && game < total * 0.5;
        run_ = busy ? run_ + 1 : 0;
        if (run_ < 3 || quiet_ > 0) return false;
        quiet_ = 600;
        return true;
    }
private:
    int run_ = 0;
    double quiet_ = 0;
};

// The CPU ends up clearly slower than it was: its speed (percent of base clock) over the last three
// minutes against minutes 1-4, from ten minutes on. Only when it is at least about as busy as it was
// then, because an idle CPU clocks down on purpose. Warns once.
class SlowdownDetector {
public:
    bool feed(double speed, double load, double dt) {
        time_ += dt;
        if (time_ < 60) return false;                    // start-up: loading, short-term boost
        if (time_ <= 240) { early_.push_back({ speed, load }); return false; }
        late_.push_back({ speed, load });
        while (late_.size() > std::max<size_t>(early_.size(), 1)) late_.pop_front();
        if (warned_ || time_ < 600 || early_.size() < 10) return false;
        base = median(early_, &R::speed);
        now = median(late_, &R::speed);
        double load0 = median(early_, &R::load), load1 = median(late_, &R::load);
        if (now < base * 0.82 && load1 >= load0 * 0.8) warned_ = true;
        return warned_;
    }
    int percentSlower() const { return base > 0 ? (int)(100 * (1 - now / base) + 0.5) : 0; }
    double base = 0, now = 0;
private:
    struct R { double speed, load; };
    template <class C> static double median(const C& c, double R::* m) {
        std::vector<double> v;
        for (const auto& r : c) v.push_back(r.*m);
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    }
    std::vector<R> early_;
    std::deque<R> late_;
    double time_ = 0;
    bool warned_ = false;
};
