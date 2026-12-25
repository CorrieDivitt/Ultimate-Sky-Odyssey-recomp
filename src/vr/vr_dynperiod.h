// B195: which display period the dynamic resolution's budget follows (vr_render.cpp, dyn_note_period). A plain struct, so that it can be tried with made-up periods.
// SteamVR reports a doubled period while frames are being missed (B178b). The shortest period counts and a longer one is accepted only after 30 s without a break; but with `guard`
// (SKYO_VR_DYNRES_GUARD, default 1) a period of 1.8 times the shortest of this session or more is never accepted unless the runtime itself reports that lower refresh rate, or (no rate reported at all) it has lasted 5 minutes unbroken.
#pragma once

namespace skyo {

struct DynPeriod {
    bool seen = false, refused = false;
    double ms = 1000.0 / 120.0, shortest = 1e9, ok_ms = 0, refused_ms = 0, unknown_from = -1;
    // period and now in ms; reported_hz() = the runtime's current refresh rate (0 = not known), asked only for a suspect period. True = a new refusal has started (log it).
    template <class Hz> bool note(double period, double now, bool guard, Hz &&reported_hz) {
        if (guard && seen && period >= 1.8 * shortest) {
            const double hz = reported_hz();
            if (!(hz > 1.0 && 1000.0 / hz >= 0.9 * period)) {
                // no rate from the runtime (no XR_FB_display_refresh_rate): the long period is taken after 5 minutes without a break
                const bool unknown = !(hz > 1.0);
                if (!unknown || unknown_from < 0 || now - refused_ms > 2000.0) unknown_from = unknown ? now : -1;
                if (!unknown || now - unknown_from < 300000.0) {
                    const bool fresh = !refused;
                    refused = true, refused_ms = now;
                    return fresh;
                }
                ms = period, shortest = period, ok_ms = now, refused = false, unknown_from = -1;
                return false;
            }
        } else unknown_from = -1;   // a shorter period in between: the count starts again
        if (refused && now - refused_ms > 2000.0) refused = false;   // the event is over after 2 s without a refused period
        if (!seen || period <= ms * 1.05 || now - ok_ms > 30000.0) ms = period, ok_ms = now, seen = true;
        if (period < shortest) shortest = period;
        return false;
    }
};

}  // namespace skyo
