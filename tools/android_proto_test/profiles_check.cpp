// The profiles.ini written by the Android app (ProfilesTest.java) as read by the firmware.
#include <cmath>
#include <cstdio>

#include "profiles.h"
#include "settings.h"

int main(int argc, char** argv) {
    auto v = nav::loadProfiles(argc > 1 ? argv[1] : "/tmp/proto_test/profiles.ini");
    int bad = 0;
    auto chk = [&](bool c, const char* w) {
        std::printf("  %s %s\n", c ? "ok  " : "FAIL", w);
        bad += !c;
    };
    chk(v.size() == 2, "firmware reads 2 profiles");
    if (v.size() == 2) {
        chk(v[0].name == "Hadron 3 XX" && v[0].wingMaker == "Dudek" && v[0].engine == "Polini Thor 190", "texts");
        chk(std::fabs(v[0].trimMaxKmh - 55) < 0.01 && std::fabs(v[0].fuelLph - 3.8) < 0.01 && std::fabs(v[0].minSinkMs - 1.15) < 0.01, "numbers");
        chk(v[1].wingType == "classic" && v[1].name == "Klasyczne łąka", "classic, Polish name");
        nav::Settings s;
        nav::applyProfile(v[0], s);
        chk(s.glider == "Dudek Hadron 3" && std::fabs(s.cruiseKmh - 42) < 0.01 && std::fabs(s.tankL - 14) < 0.01, "applied to the settings");
    }
    std::printf(bad ? "PROFILES (C++) FAILED\n" : "PROFILES (C++) OK\n");
    return bad ? 1 : 0;
}
