// Flight records (logs/flights.csv, one line per flight) and the fuel model learned from them.
//
// After landing ParaNav analyses the flight (analysis.h) and asks how much fuel is left in the tank;
// the record keeps the tank level before / after, the airtime and the flight phases. The fuel use of
// a flight is modelled as
//     used = A * airtime + B
// A = consumption in the air [l/h], B = fixed cost of a start (warm-up, ground handling, launch
// attempts) [l]. With enough flights of different lengths a least-squares fit separates the two;
// until then B stays near 0.2 l (soft prior). From 8 flights the phases are fitted too:
//     used = Ac * t_climb + As * t_level_trimmers_closed + Af * t_level_open + Ad * t_descent + B
// which gives the fuel per km with trimmers closed / open for the best return speed.
#pragma once
#include <string>
#include <vector>

#include "analysis.h"

namespace nav {

struct FlightRecord {
    std::string date;           // YYYY-MM-DD (UTC)
    std::string time;           // HH:MM takeoff (UTC)
    std::string igc;            // log file name
    std::string profile;        // gear profile
    int airtimeS = 0;
    float fuelStartL = -1, fuelEndL = -1;  // -1 = not entered
    FlightAnalysis an;          // phases, wind, speeds (an.ok may be false)
    float usedL() const { return fuelStartL >= 0 && fuelEndL >= 0 ? fuelStartL - fuelEndL : -1.f; }
};

std::vector<FlightRecord> loadRecords(const char* path);
bool saveRecords(const char* path, const std::vector<FlightRecord>& v);
bool appendRecord(const char* path, const FlightRecord& r);

struct FuelModel {
    int n = 0;                  // flights with fuel data used (this profile, last 10)
    float A = 0, B = 0;         // l/h in the air, l per start
    bool phases = false;        // phase model fitted (n >= 8)
    float aClimb = 0, aSlow = 0, aFast = 0, aDescent = 0;
    int nTrim = 0;              // flights with two trimmer settings seen
    float slowKmh = 0, fastKmh = 0;  // learned level-flight airspeeds (trimmers closed / open)
};

// Fits the model for one profile from its last 10 flights with fuel data (newer ones weigh more).
// priorLph: the profile's own estimate (used while there is little data).
FuelModel fitFuel(const std::vector<FlightRecord>& all, const std::string& profile, float priorLph);

// Fuel per km over ground for a return leg: airspeed, consumption and the headwind component
// [km/h, + = headwind]. Returns a huge value when the ground speed would be too low.
float litresPerKm(float lph, float airKmh, float headwindKmh);

}  // namespace nav
