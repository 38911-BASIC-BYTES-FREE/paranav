#include "profiles.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "settings.h"

namespace nav {

namespace {
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n' || (unsigned char)s[a] == 0xEF ||
                     (unsigned char)s[a] == 0xBB || (unsigned char)s[a] == 0xBF))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}
}  // namespace

// one list for reading and writing: key, member
#define NAV_PROFILE_FIELDS(S, F)  \
    S(wingMaker)                  \
    S(wingModel)                  \
    S(wingType)                   \
    F(wingM2)                     \
    F(weightMinKg)                \
    F(weightMaxKg)                \
    F(trimKmh)                    \
    F(trimMaxKmh)                 \
    F(barMaxKmh)                  \
    F(glideRatio)                 \
    F(glideKmh)                   \
    F(minSinkMs)                  \
    F(takeoffKg)                  \
    S(engine)                     \
    S(prop)                       \
    F(tankL)                      \
    F(fuelLph)

std::vector<GearProfile> loadProfiles(const char* path) {
    std::vector<GearProfile> v;
    FILE* f = std::fopen(path, "r");
    if (!f) return v;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        std::string l = trim(line);
        if (l.empty() || l[0] == '#' || l[0] == ';') continue;
        if (l[0] == '[') {
            size_t e = l.find(']');
            GearProfile p;
            p.name = trim(l.substr(1, e == std::string::npos ? std::string::npos : e - 1));
            if (!p.name.empty()) v.push_back(p);
            continue;
        }
        if (v.empty()) continue;
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(l.substr(0, eq)), val = trim(l.substr(eq + 1));
        GearProfile& p = v.back();
#define S(n) if (k == #n) { p.n = val; continue; }
#define F(n) if (k == #n) { p.n = (float)std::atof(val.c_str()); continue; }
        NAV_PROFILE_FIELDS(S, F)
#undef S
#undef F
    }
    std::fclose(f);
    for (auto& p : v)
        if (p.wingType != "classic") p.wingType = "reflex";
    return v;
}

bool saveProfiles(const char* path, const std::vector<GearProfile>& v) {
    FILE* f = std::fopen(path, "w");
    if (!f) return false;
    std::fprintf(f, "# ParaNav gear profiles (wing + take-off mass + engine). Edit in the Android app or here.\n"
                    "# Speeds in km/h, masses in kg, wingType = reflex | classic, 0 = unknown.\n");
    for (const auto& p : v) {
        std::fprintf(f, "\n[%s]\n", p.name.c_str());
#define S(n) std::fprintf(f, "%s=%s\n", #n, p.n.c_str());
#define F(n) std::fprintf(f, "%s=%g\n", #n, (double)p.n);
        NAV_PROFILE_FIELDS(S, F)
#undef S
#undef F
    }
    std::fclose(f);
    return true;
}

const GearProfile* findProfile(const std::vector<GearProfile>& v, const std::string& name) {
    for (const auto& p : v)
        if (p.name == name) return &p;
    return nullptr;
}

void applyProfile(const GearProfile& p, Settings& s) {
    s.glider = p.wingMaker.empty() && p.wingModel.empty() ? p.name : trim(p.wingMaker + " " + p.wingModel);
    if (p.trimKmh > 5) s.cruiseKmh = p.trimKmh;
    if (p.glideRatio > 1) s.glideRatio = p.glideRatio;
    if (p.glideKmh > 5) s.glideSpeedKmh = p.glideKmh;
    else if (p.trimKmh > 5) s.glideSpeedKmh = p.trimKmh;
    if (p.tankL > 0.5f) s.tankL = p.tankL;
}

}  // namespace nav
