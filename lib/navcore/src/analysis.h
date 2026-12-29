// Flight analysis from a saved track (no airspeed sensor, no engine data): wind, airspeed, flight
// phases, trimmer setting, engine-off glide. Used after landing (for the fuel model) and in the
// saved flight viewer.
//
// Method:
//  - the track is cut into 10 s segments: ground velocity vector (east / north) and vario;
//  - wind: in sliding 10 min windows the ground velocity vectors are fitted with a circle (centre =
//    wind, radius = airspeed) - it works when the window has headings spread round the compass
//    (circles, out-and-back legs); the whole flight is tried too;
//  - airspeed of a segment = |ground velocity - wind|;
//  - phases: climb (vario > +0.7 m/s), level (within +-0.7), descent (below -0.7);
//  - trimmers: level-flight airspeeds split into two groups (2-means) when they are at least 6 km/h
//    apart and each holds 15 % of the time - closed (slow) and open (fast);
//  - glide: descent segments at a steady airspeed - median sink and airspeed.
#pragma once
#include <cstdint>
#include <vector>

#include "flightlog.h"

namespace nav {

struct FlightAnalysis {
    bool ok = false;           // enough data (at least 3 min of flight)
    // wind
    float windCover = 0;       // share of the flight time with a wind estimate (0..1)
    float windKmh = 0, windFromDeg = 0;  // time-weighted average
    // phase times [s]
    int tClimb = 0, tLevelSlow = 0, tLevelFast = 0, tDescent = 0;
    float climbAvgMs = 0;      // average vario in climb
    // level flight airspeed [km/h] (0 = unknown, no wind)
    float levelKmh = 0;        // average
    float slowKmh = 0, fastKmh = 0;  // trimmers closed / open; fastKmh = 0: one setting only
    float fastShare = 0;       // share of the level-flight time with trimmers open
    // engine-off / throttled glide
    float glideKmh = 0, glideSinkMs = 0;  // 0 = not seen
};

FlightAnalysis analyzeFlight(const FlightLog& log);

}  // namespace nav
