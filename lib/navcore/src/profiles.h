// Gear profiles ("zestawy"): wing + take-off mass + engine. Kept in /profiles.ini on the SD card
// (written by the Android app or edited on a PC), one [section] per profile. The active profile
// is chosen in the device menu (Settings::profile); its values feed the flight computer, and what
// ParaNav learns from flights (fuel use, trim speeds, glide) is kept per profile in logs/flights.csv.
#pragma once
#include <string>
#include <vector>

namespace nav {

struct Settings;

struct GearProfile {
    std::string name;            // section name, unique (shown in the menu, IGC glider type)
    // wing
    std::string wingMaker, wingModel;
    std::string wingType = "reflex";  // reflex | classic
    float wingM2 = 0;            // flat area [m2]
    float weightMinKg = 0, weightMaxKg = 0;  // certified take-off mass range
    // manufacturer speeds [km/h]
    float trimKmh = 0;           // trimmers closed (slowest trim)
    float trimMaxKmh = 0;        // trimmers fully open
    float barMaxKmh = 0;         // with speed bar
    // performance
    float glideRatio = 0;        // best glide (manufacturer), 0 = unknown
    float glideKmh = 0;          // airspeed at best glide
    float minSinkMs = 0;         // minimum sink [m/s], 0 = unknown
    // own
    float takeoffKg = 0;         // pilot + gear + fuel
    std::string engine, prop;
    float tankL = 14;            // tank capacity
    float fuelLph = 3.5f;        // starting consumption estimate [l/h] (before ParaNav learns it)
};

std::vector<GearProfile> loadProfiles(const char* path);
bool saveProfiles(const char* path, const std::vector<GearProfile>& v);
const GearProfile* findProfile(const std::vector<GearProfile>& v, const std::string& name);
// Copies what the flight computer uses into the settings: glider name, cruise / glide speeds,
// glide ratio, tank. Fuel consumption is set separately (learned value or the profile's).
void applyProfile(const GearProfile& p, Settings& s);

}  // namespace nav
