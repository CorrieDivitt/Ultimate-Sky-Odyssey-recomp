// B279 SKYO_FLAT_EVEN_CLOCK: an even sample time for the flat camera smoothing under vsync (FIFO). The loop wakes at uneven times (fence, acquire, a late frame that the
// queue of pictures absorbs), but the screen shows one picture per refresh. So the sample time moves on by one refresh length for each picture, by more only when the
// loop's lateness does not go away again (a refresh was really missed; an absorbed gap is caught up by shorter intervals within some tens of pictures), and is pulled gently
// (3 %) towards the time the old code used (now + lead). No dependencies, so that it can be tested with made-up times.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace skyo {

struct EvenClock {
    static constexpr int kSeed = 30, kRing = 240, kWin = 48, kAhead = 12;
    static constexpr double kPull = 0.03, kResetNs = 100e6;

    double period_ns = 0.0;        // the measured refresh length; 0 = not yet known (the sample time is then the target)
    std::uint64_t extra_total = 0; // refreshes counted as really missed

    // a swapchain rebuild: the screen may be another one, measure again
    void forget() { period_ns = 0.0, init_ = false, nseed_ = 0, ring_n_ = ring_i_ = 0, sum_dt_ = sum_n_ = 0.0; }
    // a pause, a loading screen, a speed change, switching on: start again at the target, keep the refresh length
    void reset() { init_ = false; }

    // target_ns: what the old code used for this picture (now + lead). Returns the sample time to use.
    double step(double target_ns) {
        if (!init_ || target_ns - last_ > kResetNs || target_ns < last_) {
            init_ = true, t_ = last_ = target_ns, win_n_ = 0;
            return t_;
        }
        const double dt = target_ns - last_;
        last_ = target_ns;
        if (period_ns <= 0.0) {
            seed_[nseed_++] = dt;
            if (nseed_ == kSeed) {   // the mean, without outliers (early and late pictures cancel out in a mean, not in a median)
                std::sort(seed_, seed_ + kSeed);
                double s = 0;
                int m = 0;
                for (int i = 0; i < kSeed; ++i)
                    if (seed_[i] <= 3.0 * seed_[kSeed / 2]) s += seed_[i], ++m;
                period_ns = std::max(2e6, s / m);
                nseed_ = 0;
            }
            return t_ = target_ns;
        }
        t_ += period_ns;
        double e = target_ns - t_;
        if (win_n_ == kWin) {
            for (int i = 1; i < kWin; ++i) win_[i - 1] = win_[i];
            --win_n_;
        }
        win_[win_n_++] = e;
        int extra = 0;
        if (e > 2.75 * period_ns && dt > 3.5 * period_ns) {   // one wait longer than the queue of pictures can cover: the screen repeated; take it at once
            extra = static_cast<int>(std::floor(e / period_ns + 0.4));
            t_ += extra * period_ns, e -= extra * period_ns, win_n_ = 0;
            extra_total += static_cast<std::uint64_t>(extra);
        } else if (win_n_ == kWin) {
            const double lo = *std::min_element(win_, win_ + kWin);
            if (lo > 0.6 * period_ns) {   // late for every one of the last 48 pictures, so it is not being caught up: the screen showed a picture twice
                extra = std::max(1, static_cast<int>(std::floor(lo / period_ns + 0.4)));
                t_ += extra * period_ns, e -= extra * period_ns;
                for (int i = 0; i < kWin; ++i) win_[i] -= extra * period_ns;
                extra_total += static_cast<std::uint64_t>(extra);
            }
        }
        t_ += kPull * std::max(-0.5 * period_ns, std::min(0.2 * period_ns, e));   // lower on the late side: late wakes must not drag the sample time past the usual one (newer than the data)
        if (win_n_ >= kAhead) {   // ahead of the target for several pictures (the refresh length was too long, or a miss counted that was none): come back quickly, a newer sample could find no data
            const double hi = *std::max_element(win_ + win_n_ - kAhead, win_ + win_n_);
            if (hi < -0.75 * period_ns) {
                t_ += 0.1 * hi;
                for (int i = 0; i < win_n_; ++i) win_[i] -= 0.1 * hi;
            }
        }
        t_ = std::min(t_, target_ns + std::min(6e6, std::max(0.5 * period_ns, 3e6)));
        if (std::fabs(target_ns - t_) > kResetNs) t_ = target_ns, win_n_ = 0;
        // the refresh length: all the time passed over all the refreshes counted (late and early pictures cancel out)
        if (ring_n_ == kRing) sum_dt_ -= rdt_[ring_i_], sum_n_ -= rn_[ring_i_];
        else ++ring_n_;
        rdt_[ring_i_] = dt, rn_[ring_i_] = 1.0 + extra;
        sum_dt_ += dt, sum_n_ += 1.0 + extra;
        ring_i_ = (ring_i_ + 1) % kRing;
        if (ring_n_ >= 60) {
            // misses may shorten the estimate by 0.2 % at most: otherwise a too short estimate makes its own "misses" and stays
            const double m = std::max({2e6, sum_dt_ / sum_n_, sum_dt_ / (1.002 * ring_n_)});
            period_ns += (std::fabs(m - period_ns) > 0.1 * period_ns ? 0.1 : 0.02) * (m - period_ns);   // far off (seeded during a load): take it over sooner
        }
        return t_;
    }

private:
    bool init_ = false;
    double t_ = 0, last_ = 0, seed_[kSeed] = {}, win_[kWin] = {}, rdt_[kRing] = {}, rn_[kRing] = {}, sum_dt_ = 0, sum_n_ = 0;
    int nseed_ = 0, win_n_ = 0, ring_n_ = 0, ring_i_ = 0;
};

// B281 ScreenClock (SKYO_FLAT_EVEN_CLOCK 1): the refresh length comes from the screen and is never estimated from the frame rate. While pictures keep up, every picture's
// sample time moves on by one refresh (a second one is counted only when the loop's lateness stays). When they do not (the last intervals are longer than a refresh on
// average), when each picture is shown cannot be known in advance: the sample time then follows the loop, lightly smoothed (a quarter of each interval, three quarters the
// recent mean, 5 % pull to the target). whole = true (SKYO_FLAT_EVEN_CLOCK=3): whole refreshes then too; in the offline model that matched the screen worse.
// The sample is never more than kBehind (keeping up: kBehindOk) refreshes older than the target, so no lag can build up.
struct ScreenClock {
    static constexpr int kMean = 64, kWin = 48, kAhead = 12;
    static constexpr double kPull = 0.03, kResetNs = 100e6, kBehind = 1.25, kBehindOk = 2.75, kOn = 1.035, kOff = 1.018, kStep = 0.6;

    double period_ns = 0.0;   // set by the caller from the display mode; 0 = unknown (the sample time is then the target)
    bool over = false;        // pictures are not keeping up
    bool whole = false;       // whole refreshes also when not keeping up
    int refreshes = 1;        // modelled from the loop's intervals (for the log): refreshes the screen needed for the last picture

    void reset() { init_ = false; }
    double step(double target_ns) {
        const double T = period_ns;
        refreshes = 1;
        if (T <= 0.0 || !init_ || target_ns - last_ > kResetNs || target_ns < last_) {
            init_ = T > 0.0, t_ = last_ = target_ns, win_n_ = 0, owed_ = 0.0, ring_n_ = ring_i_ = 0, sum_ = 0.0, over = false;
            return target_ns;
        }
        const double dt = target_ns - last_, prev = t_;
        last_ = target_ns;
        owed_ += std::min(dt, 4.0 * T) / T;   // the model for the log: at least one refresh per picture, the rest carried over
        refreshes = std::max(1, static_cast<int>(std::floor(owed_ + 0.5)));
        owed_ = std::max(-0.5, owed_ - refreshes);
        if (ring_n_ == kMean) sum_ -= ring_[ring_i_];
        else ++ring_n_;
        ring_[ring_i_] = std::min(dt, 4.0 * T), sum_ += ring_[ring_i_], ring_i_ = (ring_i_ + 1) % kMean;
        const double mean = sum_ / ring_n_;
        if (ring_n_ >= 8) over = mean > (over ? kOff : kOn) * T;
        if (over && !whole) {
            t_ += 0.25 * std::min(dt, 4.0 * T) + 0.75 * mean;
            t_ += 0.05 * (target_ns - t_);
            win_n_ = 0;
            return bound(target_ns, prev, T);
        }
        t_ += T;
        double e = target_ns - t_;
        if (win_n_ == kWin) {
            for (int i = 1; i < kWin; ++i) win_[i - 1] = win_[i];
            --win_n_;
        }
        win_[win_n_++] = e;
        int extra = 0;
        if (e > 2.75 * T && dt > 3.5 * T) extra = static_cast<int>(std::floor(e / T + 0.4));
        else if (over) { if (e > kStep * T) extra = static_cast<int>(std::floor(e / T + 1.0 - kStep)); }
        else if (win_n_ == kWin) {
            const double lo = *std::min_element(win_, win_ + kWin);
            if (lo > 0.6 * T) extra = std::max(1, static_cast<int>(std::floor(lo / T + 0.4)));
        }
        if (extra) {
            t_ += extra * T, e -= extra * T;
            for (int i = 0; i < win_n_; ++i) win_[i] -= extra * T;
        }
        t_ += kPull * std::max(-0.5 * T, std::min(0.2 * T, e));
        if (win_n_ >= kAhead) {
            const double hi = *std::max_element(win_ + win_n_ - kAhead, win_ + win_n_);
            if (hi < -0.75 * T) {
                t_ += 0.1 * hi;
                for (int i = 0; i < win_n_; ++i) win_[i] -= 0.1 * hi;
            }
        }
        return bound(target_ns, prev, T);
    }

private:
    double bound(double target_ns, double prev, double T) {
        t_ = std::max(t_, target_ns - (over ? kBehind : kBehindOk) * T);         // bounded lag (wider while keeping up: a late wake there is caught up again)
        t_ = std::min(t_, target_ns + std::min(6e6, std::max(0.5 * T, 3e6)));    // never far past the data
        return t_ = std::max(t_, prev + 0.25 * T);                               // always forwards
    }
    double owed_ = 0.0;
    bool init_ = false;
    double t_ = 0, last_ = 0, win_[kWin] = {}, ring_[kMean] = {}, sum_ = 0;
    int win_n_ = 0, ring_n_ = 0, ring_i_ = 0;
};

}  // namespace skyo
