// Host unit tests for navcore. Run: tools/run_tests.sh
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "airspace.h"
#include "escape.h"
#include "alerts.h"
#include "bluefly.h"
#include "filexfer.h"
#include "flight.h"
#include "geo.h"
#include "logger.h"
#include "flightlog.h"
#include "profiles.h"
#include "analysis.h"
#include "fuelmodel.h"
#include "nmea.h"
#include "settings.h"
#include "terrain.h"
#include "topo.h"
#include "fanet.h"
#include "vario.h"
#include "waypoints.h"
#include "wind.h"

using namespace nav;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        checks++;                                                                \
        if (!(cond)) {                                                           \
            failures++;                                                          \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                        \
    } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

static std::string withCs(const char* body) {
    uint8_t cs = 0;
    for (const char* p = body; *p; ++p) cs ^= (uint8_t)*p;
    char b[128];
    std::snprintf(b, sizeof b, "$%s*%02X", body, cs);
    return b;
}

static void testNmea() {
    NmeaParser p;
    CHECK(!p.parseSentence(withCs("GNGGA,101530.00,5212.3456,N,02051.0000,E,1,09,0.9,123.4,M,33.0,M,,").c_str()));
    CHECK(p.parseSentence(withCs("GNRMC,101530.00,A,5212.3456,N,02051.0000,E,24.3,045.5,161126,,,A").c_str()));
    const GpsFix& f = p.fix();
    CHECK(f.valid);
    NEAR(f.lat, 52 + 12.3456 / 60, 1e-7);
    NEAR(f.lon, 20 + 51.0 / 60, 1e-7);
    NEAR(f.altMsl, 123.4, 1e-3);
    NEAR(f.speedKmh, 24.3 * 1.852, 1e-3);
    NEAR(f.courseDeg, 45.5, 1e-3);
    CHECK(f.sats == 9 && f.year == 2026 && f.month == 11 && f.day == 16 && f.hour == 10 && f.minute == 15);
    // bad checksum rejected
    CHECK(!p.parseSentence("$GNRMC,101531.00,A,5212.3456,N,02051.0000,E,24.3,045.5,161126,,,A*00"));
    CHECK(p.checksumErrors() == 1);
    // feed char by char, southern/western hemisphere
    NmeaParser q;
    std::string s1 = withCs("GPGGA,000001,3330.000,S,07030.000,W,1,05,1.5,10,M,,M,,") + "\r\n";
    std::string s2 = withCs("GPRMC,000001,A,3330.000,S,07030.000,W,0.0,,010125,,") + "\r\n";
    bool ep = false;
    for (char c : s1 + s2) ep |= q.feed(c);
    CHECK(ep);
    NEAR(q.fix().lat, -33.5, 1e-9);
    NEAR(q.fix().lon, -70.5, 1e-9);
    // void fix
    NmeaParser r;
    r.parseSentence(withCs("GPRMC,000001,V,,,,,,,010125,,").c_str());
    CHECK(!r.fix().valid);
}

static void testGeo() {
    LatLon a{52.0, 21.0}, b{52.0, 21.1};
    NEAR(distanceM(a, b), 6850, 30);  // ~6.85 km
    NEAR(bearingDeg(a, b), 90, 0.1);
    LatLon c = destination(a, 45, 10000);
    NEAR(distanceM(a, c), 10000, 1);
    NEAR(bearingDeg(a, c), 45, 0.05);
    NEAR(baroAltitude(1013.25f, 1013.25f), 0, 0.01);
    NEAR(baroAltitude(899.0f, 1013.25f), 1000, 5);
    NEAR(qnhFromAltitude(899.0f, baroAltitude(899.0f, 1020.f)), 1020.f, 0.01);
}

static void testKalman() {
    KalmanVario kv;
    float h = 300;
    unsigned seed = 1;
    for (int i = 0; i < 50 * 20; i++) {
        h += 2.0f * 0.02f;
        seed = seed * 1103515245u + 12345u;
        float noise = ((seed >> 16) % 1000 / 1000.f - 0.5f) * 0.6f;
        kv.update(h + noise, 0.02f);
    }
    NEAR(kv.vario(), 2.0, 0.2);
    NEAR(kv.altitude(), h, 0.5);
    // rebase: new level, climb rate kept, then tracking continues
    kv.rebase(h + 5);
    NEAR(kv.altitude(), h + 5, 0.01);
    NEAR(kv.vario(), 2.0, 0.2);
    for (int i = 0; i < 50 * 5; i++) {
        h += 2.0f * 0.02f;
        kv.update(h + 5, 0.02f);
    }
    NEAR(kv.vario(), 2.0, 0.1);
    NEAR(kv.altitude(), h + 5, 0.2);
    // a gap without samples (blanked e-paper refresh) is bridged with the last climb rate
    h += 2.0f * 2.5f;
    kv.update(h + 5, 2.5f);
    NEAR(kv.vario(), 2.0, 0.1);
    NEAR(kv.altitude(), h + 5, 0.2);
}

static void testWind() {
    WindEstimator w;
    float air = 38, wFrom = 270, wSpd = 20;
    float wte, wtn;
    polarToVec(wFrom + 180, wSpd, wte, wtn);
    float hdg = 0;
    for (uint32_t t = 0; t < 40; t++) {
        float ae, an;
        polarToVec(hdg, air, ae, an);
        float ve = ae + wte, vn = an + wtn;
        w.add(t, vecDir(ve, vn), std::hypot(ve, vn));
        hdg += 12;  // 30 s full circle
    }
    CHECK(w.result().valid);
    NEAR(w.result().speedKmh, 20, 1.0);
    NEAR(wrap180(w.result().fromDeg - 270), 0, 3);
    NEAR(w.result().airspeedKmh, 38, 1.0);
    // straight flight never produces an estimate
    WindEstimator s;
    for (uint32_t t = 0; t < 100; t++) s.add(t, 90, 50);
    CHECK(!s.result().valid);
}

static const char* kOpenAir = R"(* test
AC D
AN CTR TEST
AL GND
AH 2500ft AMSL
V X=52:00:00 N 021:00:00 E
DC 2

AC R
AN EPTR77 TEST
AY TRA
AL 1000ft AGL
AH FL65
DP 52:10:00 N 021:00:00 E
DP 52:10:00 N 021:10:00 E
DP 52:05:00 N 021:10:00 E
DP 52:05:00 N 021:00:00 E

AC P
AN EPP77
AL 0
AH 3000 ft MSL
V X=52.3N 20.5E
V D=-
DA 1, 90, 270
DP 52:18:00 N 020:30:00 E
)";

static void testAirspace() {
    // altitude parsing
    AltLimit a = AirspaceDb::parseAlt("FL65");
    CHECK(a.ref == AltLimit::FL && a.value == 65);
    a = AirspaceDb::parseAlt("2500ft AMSL");
    CHECK(a.ref == AltLimit::MSL);
    NEAR(a.value, 762, 0.5);
    a = AirspaceDb::parseAlt("1000 ft AGL");
    CHECK(a.ref == AltLimit::AGL);
    NEAR(a.value, 304.8, 0.1);
    a = AirspaceDb::parseAlt("1500m");
    CHECK(a.ref == AltLimit::MSL && a.value == 1500);
    a = AirspaceDb::parseAlt("1500 M AGL");
    CHECK(a.ref == AltLimit::AGL && a.value == 1500);
    CHECK(AirspaceDb::parseAlt("SFC").ref == AltLimit::GND);
    CHECK(AirspaceDb::parseAlt("0").ref == AltLimit::GND);
    CHECK(AirspaceDb::parseAlt("UNLTD").ref == AltLimit::UNL);
    CHECK(AirspaceDb::parseAlt("3000").ref == AltLimit::MSL);  // default feet MSL
    NEAR(AirspaceDb::parseAlt("3000").value, 914.4, 0.1);
    // FL to MSL conversion with QNH
    AltLimit fl{AltLimit::FL, 65};
    NEAR(fl.toMsl(NAN, 1013.25f), 1981, 1);
    NEAR(fl.toMsl(NAN, 1023.25f), 1981 + 83, 1);

    // coordinates
    double la, lo;
    CHECK(AirspaceDb::parseCoordPair("52:10:30 N 021:05:15 E", la, lo));
    NEAR(la, 52.175, 1e-6);
    NEAR(lo, 21.0875, 1e-6);
    CHECK(AirspaceDb::parseCoordPair("52:10.5N 021:05.25E", la, lo));
    NEAR(la, 52.175, 1e-6);
    CHECK(AirspaceDb::parseCoordPair("521030N 0210515E", la, lo));
    NEAR(lo, 21.0875, 1e-6);
    CHECK(AirspaceDb::parseCoordPair("33:30:00 S 070:30:00 W", la, lo));
    NEAR(la, -33.5, 1e-9);
    NEAR(lo, -70.5, 1e-9);

    AirspaceDb db;
    CHECK(db.loadOpenAirText(kOpenAir) == 3);
    const auto& z = db.zones();
    CHECK(z[0].name == "CTR TEST" && z[0].cls == "D");
    // circle radius 2 NM
    NEAR(distanceM({52, 21}, {z[0].lat[0], z[0].lon[0]}), 2 * 1852, 5);
    CHECK(z[0].act == Activation::Permanent);
    CHECK(z[1].act == Activation::Unknown);  // TRA -> scheduled
    CHECK(z[2].act == Activation::Permanent);
    CHECK(db.contains(0, 52.0, 21.0));
    CHECK(!db.contains(0, 52.05, 21.0));
    CHECK(db.contains(1, 52.12, 21.05));
    CHECK(!db.contains(1, 52.2, 21.05));
    // P zone: half circle (90->270 ccw = through north) closed by DP
    CHECK(db.contains(2, 52.31, 20.5));
    CHECK(!db.contains(2, 52.28, 20.5));

    // proximity check: inside CTR below ceiling -> violation
    AirspaceDb::Query q{52.0, 21.0, 400.f, 100.f, 1013.25f, 0.f, 0.f, 36000};
    auto hits = db.check(q);
    CHECK(!hits.empty() && hits[0].idx == 0 && hits[0].level == 2 && hits[0].insideH);
    // above CTR -> not a violation, but vertical margin known
    q.altMsl = 1000;
    hits = db.check(q);
    CHECK(!hits.empty() && hits[0].level == 0 && hits[0].vpos == VertPos::Above);
    NEAR(hits[0].vertMarginM, 1000 - 762, 1);
    // approaching EPTR77 from south at 15 m/s, 1.5 km away -> entry in ~100 s
    LatLon start = destination({52 + 5.0 / 60, 21.05}, 180, 1500);
    AirspaceDb::Query q2{start.lat, start.lon, 600.f, 100.f, 1013.25f, 0.f, 15.f, 36000};
    q2.lookAheadS = 120;
    q2.horizWarnS = 120;
    hits = db.check(q2);
    const AirspaceHit* tra = nullptr;
    for (auto& h : hits)
        if (h.idx == 1) tra = &h;
    CHECK(tra != nullptr);
    if (tra) {
        NEAR(tra->distM, 1500, 15);
        NEAR(tra->timeToEntryS, 100, 2);
        CHECK(tra->level == 1);
        NEAR(wrap180(tra->bearingDeg), 0, 1);
    }

    // activations
    FILE* f = std::fopen("/tmp/paranav_act.txt", "w");
    std::fprintf(f, "# test\ndate=2026-11-16\nEPTR77 0800-1200 1300-1400\nEPTR7 0000-2359\n");
    std::fclose(f);
    CHECK(db.loadActivations("/tmp/paranav_act.txt") == 1);  // EPTR7 must not match EPTR77
    CHECK(db.activationNow(z[1], 9 * 3600, 20261116) == Activation::Active);
    CHECK(db.activationNow(z[1], 12 * 3600 + 30 * 60, 20261116) == Activation::Inactive);
    CHECK(db.activationNow(z[1], 9 * 3600, 20261117) == Activation::Unknown);
    CHECK(db.activationNow(z[0], 9 * 3600, 20261116) == Activation::Permanent);
    // inactive zone never raises a warning
    q2.utcSec = 12 * 3600 + 30 * 60;
    q2.dateYmd = 20261116;
    hits = db.check(q2);
    for (auto& h : hits)
        if (h.idx == 1) CHECK(h.level == 0 && !h.active);

    // openflightmaps names: type first, frequencies after, split designators (CRLF, trailing spaces)
    f = std::fopen("/tmp/paranav_ofm.txt", "w");
    std::fprintf(f,
                 "* OFM\r\nAC G   \r\nAN TRA EPTR112B 126.505\r\nAH FL 95\r\nAL GND\r\nDP 50:00:00 N 019:00:00 E\r\n"
                 "DP 50:10:00 N 019:00:00 E\r\nDP 50:10:00 N 019:10:00 E\r\n"
                 "AC R\r\nAN EP R13 KARKONOSKI PARK\r\nAH 1000ft AGL\r\nAL GND\r\nDP 50:00:00 N 015:00:00 E\r\n"
                 "DP 50:10:00 N 015:00:00 E\r\nDP 50:10:00 N 015:10:00 E\r\n"
                 "AC R\r\nAN MRT 117\r\nAH 1000ft AGL\r\nAL GND\r\nDP 51:00:00 N 015:00:00 E\r\n"
                 "DP 51:10:00 N 015:00:00 E\r\nDP 51:10:00 N 015:10:00 E\r\n"
                 "AC G\r\nAN TRA EPTR112 119.0\r\nAH FL 95\r\nAL GND\r\nDP 52:00:00 N 019:00:00 E\r\n"
                 "DP 52:10:00 N 019:00:00 E\r\nDP 52:10:00 N 019:10:00 E\r\n");
    std::fclose(f);
    AirspaceDb ofm;
    CHECK(ofm.loadOpenAir("/tmp/paranav_ofm.txt") == 4);
    const auto& oz = ofm.zones();
    CHECK(oz.size() == 4 && oz[0].cls == "G" && oz[0].upper.ref == AltLimit::FL);
    f = std::fopen("/tmp/paranav_act.txt", "w");
    std::fprintf(f, "date=2026-12-30\nEPTR112B 0800-1200\nEPR13 0000-2359\nEPMRT117 1000-1100\n");
    std::fclose(f);
    CHECK(ofm.loadActivations("/tmp/paranav_act.txt") == 3);  // EPTR112B must not switch on EPTR112
    CHECK(ofm.activationNow(oz[0], 9 * 3600, 20261230) == Activation::Active);
    CHECK(ofm.activationNow(oz[1], 9 * 3600, 20261230) == Activation::Active);
    CHECK(ofm.activationNow(oz[2], 9 * 3600, 20261230) == Activation::Inactive);
    CHECK(ofm.activationNow(oz[2], 10 * 3600 + 1800, 20261230) == Activation::Active);
    CHECK(ofm.activationNow(oz[3], 9 * 3600, 20261230) == Activation::Inactive);
}

// saved flights: list (newest first), read with statistics, delete IGC + GPX
static void testFlightLog() {
    CHECK(std::system("rm -rf /tmp/pn_flights && mkdir -p /tmp/pn_flights") == 0);
    auto write = [](int y, int mo, int d, int h, int mi, int secs, auto&& fn) {
        TrackLogger lg;
        LogPoint p{(uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, 0, 54.0, 18.0, true, 0, 0, 0};
        fn(0, p);
        CHECK(lg.start("/tmp/pn_flights", p, "P", "G", "ID", "GPS", "test"));
        for (int i = 0; i <= secs; i++) {
            int t = h * 3600 + mi * 60 + i;
            p.hour = (uint8_t)((t / 3600) % 24);
            p.minute = (uint8_t)((t / 60) % 60);
            p.second = (uint8_t)(t % 60);
            fn(i, p);
            lg.add(p);
        }
        lg.stop();
    };
    // flight 1: 10 min east at 10 m/s, climb 2 m/s for 5 min then sink 1 m/s; pressure altitude 50 m below GPS
    write(2026, 11, 16, 9, 5, 600, [](int i, LogPoint& p) {
        p.lat = 54.0;
        p.lon = 18.0 + i * 10.0 / (111195.0 * std::cos(54.0 * kDeg2Rad));
        float a = 100.f + (i <= 300 ? 2.f * i : 600.f - (i - 300));
        p.gpsAlt = a;
        p.pressAlt = a - 50.f;
    });
    // flight 2: across midnight UTC (23:59 -> 00:01), standing still, GPS altitude only
    write(2026, 11, 20, 23, 59, 120, [](int, LogPoint& p) {
        p.lat = 54.1;
        p.lon = 18.1;
        p.gpsAlt = 200;
        p.pressAlt = 0;
    });
    // flight 3 (in its own folder): broken records - a 1 s altitude spike to -1500 m, a 2 s position
    // jump of 55 km, a record without any altitude; later a real level change of +600 m (gap in
    // the log) that stays: accepted after 15 s, without a climb or distance from the jump itself
    CHECK(std::system("rm -rf /tmp/pn_spikes && mkdir -p /tmp/pn_spikes") == 0);
    {
        TrackLogger lg;
        LogPoint p{2026, 10, 17, 12, 0, 0, 54.0, 18.0, true, 0, 0, 0};
        CHECK(lg.start("/tmp/pn_spikes", p, "P", "G", "ID", "GPS", "test"));
        for (int i = 0; i <= 900; i++) {
            int t = 12 * 3600 + i;
            p.hour = (uint8_t)(t / 3600); p.minute = (uint8_t)((t / 60) % 60); p.second = (uint8_t)(t % 60);
            p.lat = 54.0;
            p.lon = 18.0 + i * 10.0 / (111195.0 * std::cos(54.0 * kDeg2Rad));  // 36 km/h east
            float a = 300 + (i >= 600 ? 600.f : 0.f);
            if (i == 300) a = -1500;
            if (i == 400 || i == 401) p.lat = 54.5;
            p.gpsAlt = a;
            p.pressAlt = a - 50;
            if (i == 450) p.gpsAlt = p.pressAlt = 0;  // no altitude at all
            lg.add(p);
        }
        lg.stop();
        auto sl = listFlights("/tmp/pn_spikes");
        FlightLog sp;
        CHECK(sl.size() == 1 && loadFlight(sl[0].path, sp));
        NEAR(sp.st.minAlt, 300, 1);
        NEAR(sp.st.maxAlt, 900, 1);
        CHECK(sp.st.maxClimb < 1.0f && sp.st.maxSink > -1.0f);   // no +-150 m/s from the spike or the jump
        NEAR(sp.st.distKm, 9.0, 0.1);                              // no 2 x 55 km
        CHECK(sp.maxLat < 54.01);
        NEAR(sp.st.maxSpeedKmh, 36.0, 1.0);
        CHECK(sp.st.rejected >= 4 && sp.st.rejected <= 20);        // 1 + 2 + 1 + up to 14 while the new level settles
        NEAR(sp.pts.back().alt, 900, 1);
    }

    auto list = listFlights("/tmp/pn_flights");
    CHECK(list.size() == 2);
    CHECK(list[0].day == 20 && list[0].month == 11 && list[0].year == 2026 && list[0].durationS == 120);
    CHECK(list[1].day == 16 && list[1].startSec == 9 * 3600 + 5 * 60 && list[1].durationS == 600);
    FlightLog fl;
    CHECK(loadFlight(list[1].path, fl, 100));
    CHECK(fl.baro && fl.pts.size() <= 102 && fl.pts.size() >= 60);
    CHECK(fl.pts.front().t == 0 && fl.pts.back().t == 600);
    CHECK(fl.st.durationS == 600);
    NEAR(fl.st.takeoffAlt, 100, 1);
    NEAR(fl.st.maxAlt, 700, 1);
    NEAR(fl.st.maxClimb, 2.0, 0.05);
    NEAR(fl.st.maxSink, -1.0, 0.05);
    NEAR(fl.st.distKm, 6.0, 0.05);
    NEAR(fl.st.maxDistKm, 6.0, 0.05);
    NEAR(fl.st.maxSpeedKmh, 36.0, 0.5);
    NEAR(fl.st.avgSpeedKmh, 36.0, 0.5);
    CHECK(fl.minLon < 18.0001 && fl.maxLon > 18.09);
    FlightLog f2;
    CHECK(loadFlight(list[0].path, f2));
    CHECK(!f2.baro && f2.st.durationS == 120 && f2.pts.back().t == 120);
    NEAR(f2.pts[5].alt, 200, 0.5);
    // B record parser: negative pressure altitude, southern / western hemisphere
    IgcFix fx;
    CHECK(parseIgcB("B0905070030000S00015000WA-001200530", fx));
    CHECK(fx.valid && fx.pressAlt == -12 && fx.gpsAlt == 530 && fx.lat < 0 && fx.lon < 0);
    NEAR(fx.lat, -0.5, 1e-9);
    CHECK(!parseIgcB("B09050", fx) && !parseIgcB("HFDTEDATE:161126,01", fx));
    int y = 0, m = 0, d = 0;
    CHECK(parseIgcDate("HFDTEDATE:161126,01", y, m, d) && y == 2026 && m == 11 && d == 16);
    CHECK(parseIgcDate("HFDTE161126", y, m, d) && d == 16);
    // delete: IGC and GPX gone, the other flight stays
    std::string gpx = list[1].path.substr(0, list[1].path.size() - 4) + ".gpx";
    FILE* g = std::fopen(gpx.c_str(), "r");
    CHECK(g != nullptr);
    if (g) std::fclose(g);
    CHECK(deleteFlight(list[1].path));
    g = std::fopen(gpx.c_str(), "r");
    CHECK(g == nullptr);
    if (g) std::fclose(g);
    CHECK(listFlights("/tmp/pn_flights").size() == 1);
    CHECK(!deleteFlight("/tmp/pn_flights/none.igc"));
    // terrain under the track, computed once (constant 123 m tile at N20E020, nothing elsewhere)
    {
        CHECK(std::system("mkdir -p /tmp/pn_terr") == 0);
        FILE* h = std::fopen("/tmp/pn_terr/N20E020.hgt", "wb");
        std::vector<uint8_t> row(1201 * 2);
        for (int c = 0; c < 1201; c++) row[2 * c] = 0, row[2 * c + 1] = 123;
        for (int r = 0; r < 1201; r++) std::fwrite(row.data(), 1, row.size(), h);
        std::fclose(h);
        Terrain ter;
        ter.setDir("/tmp/pn_terr");
        FlightLog g;
        g.pts = {{0, 20.5f, 20.5f, 500}, {100, 20.6f, 20.6f, 600}, {200, 21.5f, 20.6f, 600}};
        g.st.durationS = 200;
        computeGround(g, ter);
        CHECK((int)g.ground.size() == FlightLog::kGroundN);
        CHECK(g.ground.front() == 123 && g.ground[FlightLog::kGroundN / 2] == 123 && g.ground.back() == FlightLog::kNoGround);
    }
}

// gear profiles: read / write, applied to the settings
static void testProfiles() {
    std::vector<GearProfile> v(2);
    v[0].name = "Reflex";
    v[0].wingMaker = "Dudek";
    v[0].wingModel = "Hadron 3";
    v[0].wingType = "reflex";
    v[0].trimKmh = 42;
    v[0].trimMaxKmh = 55;
    v[0].glideRatio = 8.5f;
    v[0].glideKmh = 40;
    v[0].tankL = 14;
    v[0].fuelLph = 3.8f;
    v[1].name = "Klasyczne";
    v[1].wingType = "classic";
    v[1].trimKmh = 37;
    CHECK(saveProfiles("/tmp/pn_profiles.ini", v));
    auto r = loadProfiles("/tmp/pn_profiles.ini");
    CHECK(r.size() == 2 && r[0].name == "Reflex" && r[0].wingModel == "Hadron 3" && r[1].wingType == "classic");
    NEAR(r[0].trimMaxKmh, 55, 0.01);
    NEAR(r[0].fuelLph, 3.8, 0.01);
    CHECK(findProfile(r, "Klasyczne") == &r[1] && !findProfile(r, "x"));
    Settings s;
    applyProfile(r[0], s);
    CHECK(s.glider == "Dudek Hadron 3");
    NEAR(s.cruiseKmh, 42, 0.01);
    NEAR(s.glideRatio, 8.5, 0.01);
    NEAR(s.tankL, 14, 0.01);
    // settings keep the active profile and the learned values
    s.profile = "Reflex";
    s.fuelSlowLph = 3.6f;
    s.trimFastKmh = 52;
    CHECK(s.save("/tmp/pn_set.ini"));
    Settings s2;
    CHECK(s2.load("/tmp/pn_set.ini") && s2.profile == "Reflex");
    NEAR(s2.fuelSlowLph, 3.6, 0.01);
    NEAR(s2.trimFastKmh, 52, 0.01);
}

// flight analysis: synthetic flight with a 15 km/h west wind, trimmers closed (40 km/h) and open
// (52 km/h) in several directions, a climb, circles and an engine-off glide
static void testAnalysis() {
    FlightLog l;
    double lat = 54.0, lon = 18.0, alt = 100;
    const double we = 15, wn = 0;  // wind blowing towards east (from the west)
    int t = 0;
    auto step = [&](double hdgDeg, double air, double vario, int secs) {
        for (int i = 0; i < secs; i++, t++) {
            double ve = air * std::sin(hdgDeg * kDeg2Rad) + we, vn = air * std::cos(hdgDeg * kDeg2Rad) + wn;
            lat += vn / 3.6 / 111195.0;
            lon += ve / 3.6 / (111195.0 * std::cos(lat * kDeg2Rad));
            alt += vario;
            l.pts.push_back({t, (float)lat, (float)lon, (int16_t)std::lround(alt)});
        }
    };
    step(0, 40, 1.5, 240);                         // climb out
    for (int k = 0; k < 2; k++)                    // 2 circles (40 s each)
        for (int a = 0; a < 360; a += 9) step(a, 40, 0, 1);
    const int legs[] = {0, 90, 180, 270, 45, 225, 135, 315};
    for (int k = 0; k < 8; k++) step(legs[k], k % 2 ? 52 : 40, 0, 180);  // level legs, trimmers closed / open
    for (int a = 0; a < 360; a += 9) step(a, 40, 0, 1);
    step(200, 36, -1.3, 240);                      // glide, engine off
    l.st.durationS = t;
    FlightAnalysis a = analyzeFlight(l);
    CHECK(a.ok);
    NEAR(a.windKmh, 15, 2.5);
    NEAR(a.windFromDeg, 270, 12);
    CHECK(a.windCover > 0.8f);
    NEAR(a.slowKmh, 40, 3);
    NEAR(a.fastKmh, 52, 3);
    NEAR(a.fastShare, 0.45, 0.15);
    NEAR(a.tClimb, 240, 30);
    NEAR(a.tLevelFast, 720, 80);
    NEAR(a.tDescent, 240, 30);
    NEAR(a.climbAvgMs, 1.5, 0.2);
    NEAR(a.glideKmh, 36, 4);
    NEAR(a.glideSinkMs, 1.3, 0.2);
    // too short: nothing
    FlightLog s;
    s.pts.assign(l.pts.begin(), l.pts.begin() + 100);
    s.st.durationS = 99;
    CHECK(!analyzeFlight(s).ok);
}

// fuel model: records file and the fits
static void testFuelModel() {
    std::remove("/tmp/pn_flights.csv");
    std::vector<FlightRecord> all;
    // 6 flights with used = 3.8 l/h * airtime + 0.3 l
    const float hours[] = {0.5f, 1.8f, 1.0f, 0.7f, 1.5f, 1.2f};
    for (int i = 0; i < 6; i++) {
        FlightRecord r;
        r.date = "2026-11-0" + std::to_string(i + 1);
        r.time = "10:00";
        r.igc = "f" + std::to_string(i) + ".igc";
        r.profile = "Reflex";
        r.airtimeS = (int)(hours[i] * 3600);
        r.fuelStartL = 12;
        r.fuelEndL = 12 - (3.8f * hours[i] + 0.3f);
        CHECK(appendRecord("/tmp/pn_flights.csv", r));
        all.push_back(r);
    }
    // other profile and a flight without a fuel entry: not used
    FlightRecord o = all[0];
    o.profile = "Klasyczne";
    o.fuelEndL = 0;
    CHECK(appendRecord("/tmp/pn_flights.csv", o));
    FlightRecord nf = all[1];
    nf.fuelEndL = -1;
    CHECK(appendRecord("/tmp/pn_flights.csv", nf));
    auto rd = loadRecords("/tmp/pn_flights.csv");
    CHECK(rd.size() == 8 && rd[0].profile == "Reflex" && rd[6].profile == "Klasyczne" && rd[7].usedL() < 0);
    FuelModel m = fitFuel(rd, "Reflex", 3.5f);
    CHECK(m.n == 6 && !m.phases);
    NEAR(m.A, 3.8, 0.15);
    NEAR(m.B, 0.3, 0.15);
    // one flight only: B stays near 0.2 l, A from the rest
    std::vector<FlightRecord> one(1, all[1]);
    FuelModel m1 = fitFuel(one, "Reflex", 3.5f);
    NEAR(m1.B, 0.2, 0.08);
    NEAR(m1.A, (3.8 * 1.8 + 0.3 - 0.2) / 1.8, 0.1);
    // no data: the profile's estimate
    FuelModel m0 = fitFuel(rd, "Nowy", 4.2f);
    CHECK(m0.n == 0);
    NEAR(m0.A, 4.2, 0.01);
    // phases (10 flights): climb 6, level closed 3.5, open 4.5, descent 1 l/h, start 0.3 l
    std::vector<FlightRecord> ph;
    for (int i = 0; i < 10; i++) {
        FlightRecord r;
        r.profile = "P";
        FlightAnalysis& a = r.an;
        a.ok = true;
        a.tClimb = 300 + 120 * (i % 3);
        a.tLevelSlow = 1200 + 600 * (i % 4);
        a.tLevelFast = 300 + 500 * ((i + 1) % 3);
        a.tDescent = 300 + 60 * (i % 2);
        a.slowKmh = 40;
        a.fastKmh = i % 2 ? 52 : 0;
        r.airtimeS = a.tClimb + a.tLevelSlow + a.tLevelFast + a.tDescent;
        r.fuelStartL = 14;
        r.fuelEndL = 14 - (float)(6 * a.tClimb + 3.5 * a.tLevelSlow + 4.5 * a.tLevelFast + 1.0 * a.tDescent) / 3600.f - 0.3f;
        ph.push_back(r);
    }
    FuelModel mp = fitFuel(ph, "P", 3.5f);
    CHECK(mp.phases && mp.n == 10);
    NEAR(mp.aSlow, 3.5, 0.5);
    NEAR(mp.aFast, 4.5, 0.6);
    CHECK(mp.aClimb > mp.aSlow && mp.aDescent < mp.aSlow);
    NEAR(mp.slowKmh, 40, 0.1);
    NEAR(mp.fastKmh, 52, 0.1);
    CHECK(mp.nTrim == 5);
    // best return speed: into a 25 km/h headwind the faster trim needs less fuel per km
    float ls = litresPerKm(3.5f, 40, 25), lf = litresPerKm(4.5f, 52, 25);
    CHECK(lf < ls);
    CHECK(litresPerKm(3.5f, 40, 0) < litresPerKm(5.0f, 52, 0));  // no wind: slower is cheaper
    CHECK(litresPerKm(3.5f, 40, 38) > 1e8f);                     // cannot make headway
    // delete a record (rewrite)
    rd.erase(rd.begin() + 2);
    CHECK(saveRecords("/tmp/pn_flights.csv", rd));
    CHECK(loadRecords("/tmp/pn_flights.csv").size() == 7);
}

static void testLoggerAndCup() {
    LogPoint p{2026, 11, 16, 9, 5, 7, 52.5, 20.85, true, 512.4f, 530.f, 520.f};
    CHECK(TrackLogger::igcBRecord(p) == "B0905075230000N02051000EA0051200530");
    p.lat = -0.5;
    p.lon = -0.25;
    p.pressAlt = -12;
    CHECK(TrackLogger::igcBRecord(p) == "B0905070030000S00015000WA-001200530");
    CHECK(TrackLogger::igcFileName(p, 3) == "2026-11-16-XPN-NAV-03.igc");

    WaypointDb db;
    int n = db.loadCupText(
        "name,code,country,lat,lon,elev,style,rwdir,rwlen,freq,desc\n"
        "\"Lad, Polna\",LP,PL,5205.400N,02048.300E,110.0m,3,90,200m,,\"x\"\n"
        "\"Hill\",H,PL,5210.000N,02100.000E,1000ft,1,,,,\n"
        "-----Related Tasks-----\n\"T\",,,,\n");
    CHECK(n == 2);
    CHECK(db.all()[0].name == "Lad, Polna" && db.all()[0].isLanding());
    NEAR(db.all()[0].lat, 52 + 5.4 / 60, 1e-9);
    NEAR(db.all()[1].elevM, 304.8, 0.01);
    CHECK(db.nearestLanding(52.2, 21.0) == 0);
    // route planned in the phone app: empty elevation = unknown; route length
    {
        FILE* f = std::fopen("/tmp/pn_route.cup", "w");
        std::fputs("name,code,country,lat,lon,elev,style,rwdir,rwlen,freq,desc\n"
                   "\"A\",A,,5400.000N,01800.000E,,1,,,,\n"
                   "\"B\",B,,5401.000N,01800.000E,,3,,,,\n", f);
        std::fclose(f);
        Route r;
        CHECK(r.loadCup("/tmp/pn_route.cup") == 2);
        CHECK(std::isnan(r.pts[0].elevM) && r.pts[1].isLanding());
        CHECK(r.name == "pn_route.cup" && r.path == "/tmp/pn_route.cup");
        NEAR(r.lengthM(), 1853.0, 5.0);
    }
}

static void testSettings() {
    Settings s;
    s.pilot = "Jan Kowalski";
    s.fuelFlowLph = 4.2f;
    s.flip180 = true;
    s.tzOffsetMin = 120;
    CHECK(s.save("/tmp/paranav_cfg.ini"));
    Settings t;
    CHECK(t.load("/tmp/paranav_cfg.ini"));
    CHECK(t.pilot == "Jan Kowalski" && t.flip180 && t.tzOffsetMin == 120);
    NEAR(t.fuelFlowLph, 4.2, 0.01);
    CHECK(t.isIgnoredClass("W") && !t.isIgnoredClass("R"));
}

static void testTerrain() {
    // tiny synthetic SRTM3 tile: elevation = row index (north edge row 0)
    FILE* f = std::fopen("/tmp/N10E010.hgt", "wb");
    for (int r = 0; r < 1201; r++)
        for (int c = 0; c < 1201; c++) {
            uint8_t b[2] = {(uint8_t)(r >> 8), (uint8_t)(r & 0xFF)};
            std::fwrite(b, 1, 2, f);
        }
    std::fclose(f);
    Terrain t;
    t.setDir("/tmp");
    NEAR(t.elevation(10.999999, 10.5), 0, 0.01);  // north edge
    NEAR(t.elevation(10.5, 10.5), 600, 0.01);   // middle row
    NEAR(t.elevation(10.0001, 10.2), 1199.88, 0.05);
    CHECK(std::isnan(t.elevation(20.5, 10.5)));  // missing tile
    // tiles in sub-folders with lower-case names (as unpacked from viewfinderpanoramas zips)
    (void)!std::system("rm -rf /tmp/paranav_terr && mkdir -p /tmp/paranav_terr/M10 && cp /tmp/N10E010.hgt /tmp/paranav_terr/M10/n10e010.hgt");
    Terrain t2;
    t2.setDir("/tmp/paranav_terr");
    CHECK(t2.countTiles() == 1);
    NEAR(t2.elevation(10.5, 10.5), 600, 0.01);
}

static void testFlight() {
    Settings s;
    s.fuelStartL = 10;
    s.fuelFlowLph = 3.6f;  // 1 ml/s
    s.autoQnh = false;
    FlightComputer fc(s);
    BaroSnapshot b;
    b.ok = true;
    b.pressHpa = 1000;
    b.altStd = baroAltitude(1000, 1013.25f);
    GpsFix g;
    g.valid = true;
    g.sats = 10;
    g.hdop = 0.9f;
    g.lat = 52;
    g.lon = 21;
    g.year = 2026; g.month = 11; g.day = 16;
    uint32_t t = 100;
    for (int i = 0; i < 5; i++) fc.update(g, b, t++);
    CHECK(fc.state().homeSet && fc.state().phase == Phase::Ground);
    g.speedKmh = 36;
    g.courseDeg = 90;
    g.courseValid = true;
    for (int i = 0; i < 9; i++) {
        LatLon p = destination({g.lat, g.lon}, 90, 10);
        g.lat = p.lat; g.lon = p.lon;
        fc.update(g, b, t++);
    }
    CHECK(fc.state().phase == Phase::Ground);
    LatLon p = destination({g.lat, g.lon}, 90, 10);
    g.lat = p.lat; g.lon = p.lon;
    fc.update(g, b, t++);
    CHECK(fc.state().phase == Phase::Flying);
    CHECK(fc.takeoffEvent);
    for (int i = 0; i < 600; i++) {  // 10 min flying east at 36 km/h
        LatLon q = destination({g.lat, g.lon}, 90, 10);
        g.lat = q.lat; g.lon = q.lon;
        fc.update(g, b, t++);
    }
    const NavState& n = fc.state();
    NEAR(n.fuelUsedL, 3.6 * 610 / 3600.0, 0.02);
    NEAR(n.homeDistM, 6100, 20);
    NEAR(n.homeBrg, 270, 1);
    // ETE home with no wind at cruise 40 km/h
    NEAR(n.homeEteS, n.homeDistM / (40 / 3.6), 1);
    NEAR(n.returnNeedL, n.homeEteS / 3600 * 3.6 + 15.0 / 60 * 3.6, 0.01);
    // learned trimmer speeds / consumption: no wind -> trimmers closed (less fuel per km)
    s.trimSlowKmh = 38;
    s.trimFastKmh = 52;
    s.fuelSlowLph = 3.4f;
    s.fuelFastLph = 5.0f;
    fc.update(g, b, t++);
    CHECK(!n.returnFast);
    NEAR(n.returnFlowLph, 3.4, 0.01);
    NEAR(n.homeEteS, n.homeDistM / (38 / 3.6), 1);
    NEAR(n.returnNeedL, n.homeEteS / 3600 * 3.4 + 15.0 / 60 * 3.6, 0.01);
    s.fuelFastLph = 4.0f;  // open trimmers now cheaper per km even without wind
    fc.update(g, b, t++);
    CHECK(n.returnFast);
    NEAR(n.homeEteS, n.homeDistM / (52 / 3.6), 1);
    s.trimSlowKmh = s.trimFastKmh = s.fuelSlowLph = s.fuelFastLph = 0;
    fc.update(g, b, t++);
    // glide arrival with no wind: alt - dist/LD - elev
    float arr = fc.glideArrival(n.homeLat, n.homeLon, n.homeElev);
    NEAR(arr, n.altMsl - n.homeDistM / s.glideRatio - n.homeElev, 0.5);
    // landing: no terrain data -> after 60 s still the question, after another 4 min the flight ends by itself
    uint32_t stopT = t;
    g.speedKmh = 0;
    for (int i = 0; i < 61; i++) fc.update(g, b, t++);
    CHECK(fc.state().phase == Phase::Flying && fc.state().landingAsk);
    CHECK(fc.state().landingEndInS > 230 && fc.state().landingEndInS <= FlightComputer::kLandAutoEndS);
    for (int i = 0; i < (int)FlightComputer::kLandAutoEndS + 1 && fc.state().phase == Phase::Flying; i++) fc.update(g, b, t++);
    CHECK(fc.state().phase == Phase::Ground && fc.lastFlight.valid && !fc.state().landingAsk);
    NEAR(fc.lastFlight.distKm, 6.1, 0.1);
    // flight time ends when the movement stopped, not when the flight was closed
    NEAR((double)fc.lastFlight.durationS, (double)(stopT - 105), 1.5);  // takeoff = first fast sample (t = 105)
    // manual QNH via known altitude
    fc.setAltitude(250);
    fc.update(g, b, t++);
    NEAR(fc.state().altMsl, 250, 0.5);
}

// "LANDED?" question: answers, movement, hovering high above the terrain
static void testLandingQuestion() {
    Settings s;
    s.autoQnh = false;
    BaroSnapshot b;
    b.ok = true;
    b.pressHpa = 1000;
    b.altStd = baroAltitude(1000, 1013.25f);  // ~111 m
    Terrain ter;
    ter.setDir("/tmp");  // N10E010.hgt from testTerrain: elevation 0 at the north edge, 600 m in the middle
    auto fly = [&](FlightComputer& fc, GpsFix& g, uint32_t& t) {
        g.valid = true; g.sats = 10; g.hdop = 0.9f; g.year = 2026; g.month = 11; g.day = 22;
        g.courseDeg = 90; g.courseValid = true;
        g.speedKmh = 0;
        for (int i = 0; i < 3; i++) fc.update(g, b, t++);
        g.speedKmh = 36;
        for (int i = 0; i < 15; i++) {
            LatLon p = destination({g.lat, g.lon}, 90, 10);
            g.lat = p.lat; g.lon = p.lon;
            fc.update(g, b, t++);
        }
        CHECK(fc.state().phase == Phase::Flying);
        g.speedKmh = 0;
    };
    {   // low above the ground (terrain 600 m, aircraft ~111 m): question; STILL FLYING -> quiet for 5 min
        FlightComputer fc(s);
        fc.setTerrain(&ter);
        GpsFix g; g.lat = 10.5; g.lon = 10.5;
        uint32_t t = 1000;
        fly(fc, g, t);
        for (int i = 0; i < 60; i++) fc.update(g, b, t++);
        CHECK(fc.state().landingAsk && fc.state().landingStillS >= 59);
        fc.answerStillFlying();
        CHECK(!fc.state().landingAsk);
        for (int i = 0; i < 290; i++) fc.update(g, b, t++);
        CHECK(fc.state().phase == Phase::Flying && !fc.state().landingAsk);  // still quiet
        for (int i = 0; i < 15; i++) fc.update(g, b, t++);
        CHECK(fc.state().landingAsk);                                          // asks again after 5 min
        // movement closes the question; 6 km/h is still "not moving" while asking (hysteresis)
        g.speedKmh = 6;
        fc.update(g, b, t++);
        CHECK(fc.state().landingAsk);
        g.speedKmh = 12;
        fc.update(g, b, t++);
        CHECK(!fc.state().landingAsk && fc.state().phase == Phase::Flying);
        // LANDED: ends at the next update, landing event once
        g.speedKmh = 0;
        for (int i = 0; i < 400 && !fc.state().landingAsk; i++) fc.update(g, b, t++);
        CHECK(fc.state().landingAsk);
        fc.answerLanded();
        CHECK(!fc.state().landingAsk && fc.state().phase == Phase::Flying);
        fc.update(g, b, t++);
        CHECK(fc.state().phase == Phase::Ground && fc.landingEvent && fc.lastFlight.valid);
        fc.update(g, b, t++);
        CHECK(!fc.landingEvent);
    }
    {   // hovering well above the ground (terrain 0 m, aircraft ~111 m): no question, the flight goes on
        FlightComputer fc(s);
        fc.setTerrain(&ter);
        GpsFix g; g.lat = 10.9999; g.lon = 10.5;
        uint32_t t = 5000;
        fly(fc, g, t);
        CHECK(fc.state().aglTerrain > 50);
        for (int i = 0; i < 900; i++) fc.update(g, b, t++);
        CHECK(fc.state().phase == Phase::Flying && !fc.state().landingAsk);
    }
}

static void testAlerts() {
    AlertManager a;
    CHECK(a.set(AL_AIRSPACE_NEAR, true, 10, "x", "y", 5));
    CHECK(a.top() == AL_AIRSPACE_NEAR);
    a.ack(AL_AIRSPACE_NEAR, 11);
    CHECK(a.top() == -1 && a.topAny() == AL_AIRSPACE_NEAR);
    CHECK(!a.set(AL_AIRSPACE_NEAR, true, 12, "x", "y", 5));
    CHECK(a.set(AL_AIRSPACE_NEAR, true, 13, "x", "y", 6));  // another zone -> new alert
    CHECK(a.set(AL_AIRSPACE_IN, true, 14, "in", "", 6));
    CHECK(a.top() == AL_AIRSPACE_IN);
    a.ack(AL_AIRSPACE_IN, 15);
    a.set(AL_AIRSPACE_IN, true, 100, "in", "", 6);
    CHECK(a.get(AL_AIRSPACE_IN).acked);
    CHECK(a.set(AL_AIRSPACE_IN, true, 200, "in", "", 6));  // re-armed after 120 s
}

static void testBlueFly() {
    BlueFlyParser p;
    // PRS stream, fragmented like BLE notifications (20 bytes)
    std::string s = "PRS 18A92\nPRS 18A9\x33\nBFV 12\n_PRS 18A90\r\n";
    int samples = 0;
    float last = 0;
    for (char c : s)
        if (p.feed(c)) {
            samples++;
            last = p.sample().pressureHpa;
        }
    CHECK(samples == 3);
    NEAR(last, 0x18A90 / 100.0, 1e-3);
    CHECK(std::string(p.format()) == "_PRS");
    // LK8EX1 with checksum: pressure in Pa, battery as percent+1000
    std::string lk = withCs("LK8EX1,98765,99999,-12,21.5,1085") + "\n";
    samples = 0;
    for (char c : lk)
        if (p.feed(c)) samples++;
    CHECK(samples == 1 && p.sample().kind == BlueFlyParser::Kind::Pressure);
    NEAR(p.sample().pressureHpa, 987.65, 1e-3);
    CHECK(p.batteryPct() == 85);
    NEAR(p.temperatureC(), 21.5, 1e-3);
    // LK8EX1 without pressure -> altitude
    CHECK(p.parseLine(withCs("LK8EX1,999999,1234,50,20,3.95").c_str()));
    CHECK(p.sample().kind == BlueFlyParser::Kind::Altitude && p.sample().altStd == 1234);
    NEAR(p.batteryVolts(), 3.95, 1e-3);
    // LXWP0 altitude
    CHECK(p.parseLine(withCs("LXWP0,N,,456.7,1.2,,,,,,,,").c_str()));
    NEAR(p.sample().altStd, 456.7, 1e-3);
    // bad checksum, GPS sentences and junk are ignored
    CHECK(!p.parseLine("$LK8EX1,98765,99999,-12,21.5,1085*00"));
    CHECK(!p.parseLine(withCs("GPRMC,101530.00,A,5212.3456,N,02051.0000,E,24.3,045.5,161126,,,A").c_str()));
    CHECK(!p.parseLine("PRS zzz"));
    CHECK(p.parseLine(withCs("XCTOD,77,19").c_str()) == false && p.batteryPct() == 77);
}

static void testGpsVario() {
    // no barometer: altitude and vario come from GPS
    Settings s;
    s.autoQnh = false;
    FlightComputer fc(s);
    BaroSnapshot none;  // ok = false
    GpsFix g;
    g.valid = true; g.sats = 9; g.hdop = 1; g.lat = 52; g.lon = 21; g.year = 2026; g.month = 1; g.day = 1;
    float alt = 200;
    for (uint32_t t = 1; t <= 60; t++) {
        alt += 2.0f;
        g.altMsl = alt;
        fc.update(g, none, t);
    }
    CHECK(fc.state().altSource == AltSource::Gps);
    NEAR(fc.state().altMsl, alt, 0.01);
    NEAR(fc.state().vario, 2.0, 0.4);
    BaroSnapshot b;
    b.ok = true;
    b.source = AltSource::BlueFly;
    b.altStd = 500;
    fc.update(g, b, 61);
    CHECK(fc.state().altSource == AltSource::BlueFly);
    // Kalman restarts after a long gap instead of using a bogus dt
    KalmanVario kv;
    kv.update(100, 0.02f);
    kv.update(300, 10.0f);
    NEAR(kv.altitude(), 300, 0.01);
    NEAR(kv.vario(), 0, 0.01);
}

static void testFileXfer() {
    (void)!std::system("rm -rf /tmp/pn_root && mkdir -p /tmp/pn_root/airspace /tmp/pn_root/waypoints");
    // an old airspace file that "replace" must remove; activations.txt must survive
    FILE* f = std::fopen("/tmp/pn_root/airspace/old.txt", "w");
    std::fputs(kOpenAir, f);
    std::fclose(f);
    f = std::fopen("/tmp/pn_root/airspace/activations.txt", "w");
    std::fputs("date=2026-11-16\n", f);
    std::fclose(f);

    std::vector<std::string> out;
    FileReceiver rx("/tmp/pn_root");
    rx.setNotify([&](const std::string& s) { out.push_back(s); });
    std::string data = std::string(kOpenAir) + std::string(kOpenAir);  // 6 zones, > 1 window? no - make it bigger
    while (data.size() < 10000) data += "* padding comment line to make the file longer than one window\n";
    uint32_t crc = crc32Update(0, (const uint8_t*)data.data(), data.size());
    CHECK(crc32Update(0, (const uint8_t*)"123456789", 9) == 0xCBF43926u);  // standard check value
    char cmd[128];
    std::snprintf(cmd, sizeof cmd, "BEGIN airspace %zu %08x 1 Łódź strefy.txt", data.size(), crc);
    rx.onCtrl(cmd);
    CHECK(!out.empty() && out.back() == "OK BEGIN 4096");
    auto chunk = [&](uint32_t off, size_t len) {
        std::vector<uint8_t> b(4 + len);
        b[0] = off & 0xFF; b[1] = (off >> 8) & 0xFF; b[2] = (off >> 16) & 0xFF; b[3] = off >> 24;
        std::memcpy(b.data() + 4, data.data() + off, len);
        rx.onData(b.data(), b.size());
    };
    uint32_t off = 0;
    int acks = 0;
    while (off < data.size()) {
        size_t len = std::min<size_t>(240, data.size() - off);
        chunk(off, len);
        off += (uint32_t)len;
        if (off == 2400) {  // simulate a lost packet: skip one, device must ask to resend
            chunk(off + 240, 240);
            CHECK(out.back() == "ERR SEQ 2400");
        }
    }
    for (auto& s : out) if (s.rfind("ACK ", 0) == 0) acks++;
    CHECK(acks == 3);  // 4096, 8192, end
    CHECK(out.back() == "ACK " + std::to_string(data.size()));
    rx.onCtrl("END");
    CHECK(out.back() == "OK RECEIVED");
    FileReceiver::Pending p;
    CHECK(rx.takePending(p) && p.kind == "airspace" && p.replace);
    std::string msg;
    int count = 0;
    CHECK(FileReceiver::install("/tmp/pn_root", p, msg, count));
    CHECK(count == 6);
    CHECK(msg == "airspace/Lodz_strefy.txt");
    FILE* chk = std::fopen("/tmp/pn_root/airspace/old.txt", "r");
    CHECK(chk == nullptr);  // replaced
    if (chk) std::fclose(chk);
    chk = std::fopen("/tmp/pn_root/airspace/activations.txt", "r");
    CHECK(chk != nullptr);  // kept
    if (chk) std::fclose(chk);

    // wrong CRC is rejected, nothing installed
    out.clear();
    rx.onCtrl("BEGIN waypoints 10 deadbeef 0 a.cup");
    uint8_t pkt[14] = {0, 0, 0, 0, '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};
    rx.onData(pkt, sizeof pkt);
    rx.onCtrl("END");
    CHECK(out.back() == "ERR CRC");
    CHECK(!rx.takePending(p));
    // a file that is not OpenAir is rejected at install time
    std::string junk = "hello world\n";
    std::snprintf(cmd, sizeof cmd, "BEGIN airspace %zu %08x 0 junk.txt", junk.size(),
                  crc32Update(0, (const uint8_t*)junk.data(), junk.size()));
    rx.onCtrl(cmd);
    std::vector<uint8_t> b(4 + junk.size(), 0);
    std::memcpy(b.data() + 4, junk.data(), junk.size());
    rx.onData(b.data(), b.size());
    rx.onCtrl("END");
    CHECK(rx.takePending(p));
    CHECK(!FileReceiver::install("/tmp/pn_root", p, msg, count));
    CHECK(!p.replace && !p.activate);
    // flags: 2 = keep other routes, make this one active; 3 = replace + active
    std::string rt = "name,code\n\"A\",A,,5400.000N,01800.000E,,1,,,,\n";
    for (int fl : {2, 3}) {
        std::snprintf(cmd, sizeof cmd, "BEGIN route %zu %08x %d plan.cup", rt.size(),
                      crc32Update(0, (const uint8_t*)rt.data(), rt.size()), fl);
        rx.onCtrl(cmd);
        std::vector<uint8_t> rb(4 + rt.size(), 0);
        std::memcpy(rb.data() + 4, rt.data(), rt.size());
        rx.onData(rb.data(), rb.size());
        rx.onCtrl("END");
        CHECK(rx.takePending(p) && p.kind == "route" && p.activate && p.replace == (fl == 3));
        CHECK(FileReceiver::install("/tmp/pn_root", p, msg, count) && msg == "route/plan.cup" && count == 1);
    }
    // gear profiles: fixed file /profiles.ini, the name = profile to make active
    {
        std::string pf = "[Hadron 3 XX]\nwingMaker=Dudek\ntrimKmh=42\n\n[Klasyczne]\ntrimKmh=37\n";
        std::snprintf(cmd, sizeof cmd, "BEGIN profiles %zu %08x 2 Hadron 3 XX", pf.size(), crc32Update(0, (const uint8_t*)pf.data(), pf.size()));
        rx.onCtrl(cmd);
        std::vector<uint8_t> pb(4 + pf.size(), 0);
        std::memcpy(pb.data() + 4, pf.data(), pf.size());
        rx.onData(pb.data(), pb.size());
        rx.onCtrl("END");
        CHECK(rx.takePending(p) && p.kind == "profiles" && p.activate && p.name == "Hadron 3 XX");
        CHECK(FileReceiver::install("/tmp/pn_root", p, msg, count) && msg == "profiles.ini" && count == 2);
        CHECK(loadProfiles("/tmp/pn_root/profiles.ini").size() == 2);
    }
    // path safety
    out.clear();
    rx.onCtrl("DEL ../config.ini");
    CHECK(out.back() == "ERR PATH");
    rx.onCtrl("DEL airspace/../../x");
    CHECK(out.back() == "ERR PATH");
    rx.onCtrl("BEGIN firmware 10 0 0 x.bin");
    CHECK(out.back() == "ERR KIND");
    rx.onCtrl("BEGIN airspace 99999999 0 0 x.txt");
    CHECK(out.back() == "ERR SIZE");
    rx.onCtrl("LIST");
    CHECK(out.back() == "OK LIST 3");  // airspace + activations + route/plan.cup
    CHECK(FileReceiver::sanitize("../../.hidden name!.TXT", ".txt") == "hidden_name.txt");
}

// ---------------------------------------------------------------- topo map
static std::vector<uint8_t> packbitsEnc(const uint8_t* d, size_t n) {
    std::vector<uint8_t> o;
    size_t i = 0;
    while (i < n) {
        size_t r = 1;
        while (i + r < n && d[i + r] == d[i] && r < 128) r++;
        if (r >= 3) {
            o.push_back((uint8_t)(257 - r));
            o.push_back(d[i]);
            i += r;
            continue;
        }
        size_t s = i, k = 0;
        while (i < n && k < 128) {
            size_t rr = 1;
            while (i + rr < n && d[i + rr] == d[i] && rr < 3) rr++;
            if (rr >= 3) break;
            i++;
            k++;
        }
        o.push_back((uint8_t)(k - 1));
        o.insert(o.end(), d + s, d + s + k);
    }
    return o;
}

static void testTopo() {
    using namespace nav;
    // projection round trip + known value (tile of Gdansk at z14)
    double px, py, la, lo;
    topoToPixel(54.35, 18.65, 14, px, py);
    CHECK((int)(px / 256) == 9040 && (int)(py / 256) == 5233);
    topoToLatLon(px, py, 14, la, lo);
    CHECK(std::fabs(la - 54.35) < 1e-7 && std::fabs(lo - 18.65) < 1e-7);
    CHECK(std::fabs(topoMetresPerPixel(54.35, 14) - 5.57) < 0.05);

    // decoder: plain and XOR-8 records
    std::vector<uint8_t> bmp(kTopoTileBytes);
    for (int y = 0; y < 256; y++)
        for (int b = 0; b < 32; b++) bmp[y * 32 + b] = (y % 8 == 0) ? 0xFE : (uint8_t)((y * 7 + b * 13) % 251 == 0 ? 0x81 : 0);
    uint32_t crc = crc32Update(0, bmp.data(), bmp.size());
    for (int mode = 0; mode < 2; mode++) {
        std::vector<uint8_t> src = bmp;
        if (mode == 1)
            for (int k = kTopoTileBytes - 1; k >= 256; k--) src[k] ^= bmp[k - 256];
        std::vector<uint8_t> rec = {(uint8_t)mode, 0, 0, 0, (uint8_t)crc, (uint8_t)(crc >> 8), (uint8_t)(crc >> 16),
                                    (uint8_t)(crc >> 24)};
        auto pk = packbitsEnc(src.data(), src.size());
        rec.insert(rec.end(), pk.begin(), pk.end());
        std::vector<uint8_t> out(kTopoTileBytes, 0x55);
        CHECK(topoDecodeTile(rec.data(), rec.size(), out.data()));
        CHECK(out == bmp);
        rec[20] ^= 1;  // corruption -> CRC fails (or structure error)
        CHECK(!topoDecodeTile(rec.data(), rec.size(), out.data()));
        CHECK(!topoDecodeTile(rec.data(), 5, out.data()));
    }

    // map folder made by tools/topo/make_tiles.py (optional: PARANAV_TOPO_DIR=<out>/maps)
    const char* dir = std::getenv("PARANAV_TOPO_DIR");
    if (dir) {
        TopoMap m;
        m.setDir(dir);
        CHECK(m.scan() >= 1);
        const TopoArea& a = m.areas()[0];
        CHECK(m.areaFor(a.lat0, a.lon0) == 0);
        CHECK(m.areaFor(a.lat0 + 5, a.lon0) == -1);
        int ok = 0, white = 0, nodata = 0, err = 0;
        for (int z = kTopoMinZoom; z <= kTopoMaxZoom; z++) {
            if (!a.hasZoom(z)) continue;
            double cx, cy;
            topoToPixel(a.lat0, a.lon0, z, cx, cy);
            int r = 3 + (z - 10) * 4;
            for (int ty = (int)(cy / 256) - r; ty <= (int)(cy / 256) + r; ty++)
                for (int tx = (int)(cx / 256) - r; tx <= (int)(cx / 256) + r; tx++) {
                    const uint8_t* b;
                    switch (m.tile(0, z, tx, ty, &b)) {
                        case TopoTile::Ok: ok++; CHECK(b != nullptr); break;
                        case TopoTile::White: white++; break;
                        case TopoTile::NoData: nodata++; break;
                        case TopoTile::Error: err++; break;
                    }
                }
        }
        std::printf("topo: %d tiles ok, %d white, %d no data, %d errors\n", ok, white, nodata, err);
        CHECK(ok > 50 && err == 0 && m.errors() == 0);
        const uint8_t* b1;
        double cx, cy;
        topoToPixel(a.lat0, a.lon0, 12, cx, cy);
        CHECK(m.tile(0, 12, (int)(cx / 256), (int)(cy / 256), &b1) != TopoTile::Error);
    }
}

// ---------------------------------------------------------------- FANET
static void testFanet() {
    using namespace nav;
    FanetOwn o;
    o.lat = 54.3521; o.lon = 18.6466; o.altM = 812; o.speedKmh = 47.5f; o.climbMs = -1.3f; o.headingDeg = 271;
    o.aircraft = FA_PARAGLIDER; o.online = true;
    uint8_t b[64];
    size_t n = fanetEncodeTracking(b, sizeof b, 0xFD1A2B, o);
    CHECK(n == 15);
    CHECK(b[0] == 0x01 && b[1] == 0xFD && b[2] == 0x2B && b[3] == 0x1A);
    FanetPacket p;
    CHECK(fanetDecode(b, n, p));
    CHECK(p.type == FT_TRACKING && p.src == 0xFD1A2B && p.online && p.aircraft == FA_PARAGLIDER);
    CHECK(std::fabs(p.lat - o.lat) < 2e-5 && std::fabs(p.lon - o.lon) < 3e-5);
    CHECK(p.altM == 812 && std::fabs(p.speedKmh - 47.5f) < 0.01f && std::fabs(p.climbMs + 1.3f) < 0.01f);
    CHECK(std::fabs(p.headingDeg - 271) < 1.5f);
    // large values use the x4 / x5 scales
    o.altM = 3050; o.speedKmh = 120; o.climbMs = 9.5f; o.lat = -33.9; o.lon = -70.6; o.online = false;
    n = fanetEncodeTracking(b, sizeof b, 0xFD0001, o);
    CHECK(fanetDecode(b, n, p));
    CHECK(std::fabs(p.altM - 3052) <= 4 && std::fabs(p.speedKmh - 120) <= 1.5f && std::fabs(p.climbMs - 9.5f) <= 0.3f);
    CHECK(!p.online && std::fabs(p.lat + 33.9) < 2e-5 && std::fabs(p.lon + 70.6) < 3e-5);
    // name, ground tracking, extended header + unicast, service with wind
    n = fanetEncodeName(b, sizeof b, 0xFD1A2B, "Krzysztof");
    CHECK(fanetDecode(b, n, p) && p.type == FT_NAME && p.name == "Krzysztof");
    n = fanetEncodeName(b, sizeof b, 0xFD1A2B, "Łukasz Żółć");
    CHECK(fanetDecode(b, n, p) && p.name == "Lukasz Zolc");
    n = fanetEncodeGround(b, sizeof b, 0xFD1A2B, 54.1, 18.2, 9, true);
    CHECK(fanetDecode(b, n, p) && p.type == FT_GROUND && p.groundType == 9 && p.online);
    uint8_t ext[] = {0x82, 0x11, 0x34, 0x12, 0x20, 0xFD, 0x2B, 0x1A, 'A', 'n', 'n', 'a'};
    CHECK(fanetDecode(ext, sizeof ext, p) && p.type == FT_NAME && p.name == "Anna" && p.src == 0x111234);
    uint8_t svc[] = {0x04, 0x01, 0x00, 0x05, 0x20, 0, 0, 0, 0, 0, 0, 64, 50, 0x80 | 20};
    CHECK(fanetDecode(svc, sizeof svc, p) && p.hasWind && std::fabs(p.windDirDeg - 90) < 0.1f &&
          std::fabs(p.windKmh - 10) < 0.01f && std::fabs(p.gustKmh - 20) < 0.01f);
    CHECK(!fanetDecode(b, 3, p));
    CHECK(fanetTrackingIntervalMs(0) == 5000 && fanetTrackingIntervalMs(9) == 5000 && fanetTrackingIntervalMs(25) == 15000);
    CHECK(fanetAddrStr(0xFD1A2B) == "FD1A2B");
    CHECK(clockPosition(0) == 12 && clockPosition(60) == 2 && clockPosition(-90) == 9 && clockPosition(350) == 12);

    // traffic: head-on at 2 km, same height, both 40 km/h -> closing 22 m/s -> CPA ~0 in ~90 s (> 60 s window)
    TrafficDb db;
    TrafficOwn me;
    me.valid = me.flying = true; me.lat = 54.0; me.lon = 18.0; me.altM = 500; me.speedKmh = 40; me.trackDeg = 0;
    LatLon q = destination({54.0, 18.0}, 0, 1500);
    FanetPacket t;
    t.type = FT_TRACKING; t.src = 0x011234; t.hasPos = true; t.lat = q.lat; t.lon = q.lon; t.altM = 520;
    t.speedKmh = 40; t.headingDeg = 180; t.aircraft = FA_PARAGLIDER;
    db.onPacket(t, 1000, -90);
    db.evaluate(me, 1000);
    CHECK(db.list().size() == 1 && db.list()[0].level == 1);
    CHECK(std::fabs(db.list()[0].distM - 1500) < 5 && std::fabs(db.list()[0].dzM - 20) < 0.1f);
    CHECK(db.list()[0].cpaS == 60 && std::fabs(db.list()[0].cpaM - 167) < 5);
    q = destination({54.0, 18.0}, 0, 800);  // 36 s to CPA -> caution
    t.lat = q.lat; t.lon = q.lon;
    db.onPacket(t, 2000, -80);
    db.evaluate(me, 2000);
    CHECK(db.list()[0].level == 2);
    q = destination({54.0, 18.0}, 0, 300);  // 13 s -> alarm
    t.lat = q.lat; t.lon = q.lon;
    db.onPacket(t, 3000, -70);
    db.evaluate(me, 3000);
    CHECK(db.maxLevel() == 3);
    t.altM = 800;  // 300 m above -> only "nearby"
    db.onPacket(t, 3500, -70);
    db.evaluate(me, 3500);
    CHECK(db.maxLevel() == 1);
    // on the ground: no warnings; old entries age out; names attach
    t.altM = 520;
    db.onPacket(t, 4000, -70);
    me.flying = false;
    db.evaluate(me, 4000);
    CHECK(db.maxLevel() == 1);
    FanetPacket nm;
    nm.type = FT_NAME; nm.src = 0x011234; nm.name = "Ola";
    db.onPacket(nm, 4100, -70);
    CHECK(db.find(0x011234)->name == "Ola");
    db.evaluate(me, 25000);
    CHECK(db.list()[0].stale() && db.list()[0].level == 0);
    db.evaluate(me, 130000);
    CHECK(db.list().empty());
    CHECK(db.recent(130000) == 0);
}


static void testEscape() {
    // square R zone 52.00..52.10 N, 21.00..21.16 E (about 11 x 11 km), 300..1000 m MSL,
    // and a P zone right above it (1000..2000 m) over the eastern half
    const char* txt =
        "AC R\nAN SQUARE\nAL 300m MSL\nAH 1000m MSL\n"
        "DP 52:00:00 N 021:00:00 E\nDP 52:06:00 N 021:00:00 E\nDP 52:06:00 N 021:09:36 E\nDP 52:00:00 N 021:09:36 E\n"
        "AC P\nAN ABOVE\nAL 1000m MSL\nAH 2000m MSL\n"
        "DP 52:00:00 N 021:04:48 E\nDP 52:06:00 N 021:04:48 E\nDP 52:06:00 N 021:09:36 E\nDP 52:00:00 N 021:09:36 E\n"
        "AC G\nAN IGNORED\nAL GND\nAH 5000m MSL\n"
        "DP 51:00:00 N 020:00:00 E\nDP 53:00:00 N 020:00:00 E\nDP 53:00:00 N 022:00:00 E\nDP 51:00:00 N 022:00:00 E\n";
    AirspaceDb db;
    CHECK(db.loadOpenAirText(txt) == 3);
    Settings set;  // G is ignored by default
    EscapeQuery q;
    q.groundMsl = 100;
    q.trackDeg = 0;
    q.gsMs = 11;
    // near the west edge, mid altitude: fly west (270), about 1 km incl. margin
    q.lat = 52.05; q.lon = 21.015; q.altMsl = 600;
    EscapeResult r = planEscape(db, q, &set);
    CHECK(r.inside && r.zones.size() == 1);
    CHECK(r.best.valid && r.best.kind == EscapeOption::Horizontal);
    NEAR(r.best.bearingDeg, 270, 5);
    NEAR(r.horiz.distM, 1030 + 150, 120);
    CHECK(r.down.valid && r.up.valid);
    // close below the ceiling in the western half: climbing 50+30 m beats ~4 km of flying
    q.lon = 21.05; q.altMsl = 950;
    r = planEscape(db, q, &set);
    CHECK(r.best.valid && r.best.kind == EscapeOption::Up);
    NEAR(r.up.targetAlt, 1030, 1);
    // same, but in the eastern half the P zone sits on top: up means above 2000 m -> fly out instead
    q.lon = 21.12; q.lat = 52.05;
    r = planEscape(db, q, &set);
    NEAR(r.up.targetAlt, 2030, 1);
    CHECK(r.best.kind != EscapeOption::Up);
    // just above the floor: descend
    q.lon = 21.05; q.altMsl = 330;
    r = planEscape(db, q, &set);
    CHECK(r.best.valid && r.best.kind == EscapeOption::Down);
    NEAR(r.down.targetAlt, 270, 1);
    // floor too close to the ground: descending is not offered
    q.groundMsl = 250;
    r = planEscape(db, q, &set);
    CHECK(!r.down.valid);
    // outside (below the floor): nothing to do
    q.groundMsl = 100; q.altMsl = 200;
    r = planEscape(db, q, &set);
    CHECK(!r.inside && !r.best.valid);
    // horizontal search crosses touching zones: in P (above, east half) at 1500 m: P spans 21.08..21.16,
    // nearest exit is the P boundary itself (R below does not block at 1500 m)
    q.lat = 52.05; q.lon = 21.09; q.altMsl = 1500;
    r = planEscape(db, q, &set);
    CHECK(r.inside && r.horiz.valid);
    NEAR(r.horiz.bearingDeg, 270, 5);

    // route check: a line crossing the square west -> east, and a leg that stays outside
    std::vector<LatLon> path = {{52.05, 20.9}, {52.05, 21.3}, {52.2, 21.3}};
    auto rc = checkRoute(db, path, &set, 0, 0, 1013.25f, 1000.f, [](double, double) { return 100.f; });
    CHECK(rc.size() == 2);
    if (rc.size() == 2) {
        CHECK(db.zones()[rc[0].zone].name == "SQUARE" && rc[0].conflict);
        NEAR(rc[0].atKm, 6.9, 0.3);
        NEAR(rc[0].floorAglM, 200, 1);
        CHECK(db.zones()[rc[1].zone].name == "ABOVE" && rc[1].conflict);  // floor 900 m AGL < 1000
    }
    rc = checkRoute(db, path, &set, 0, 0, 1013.25f, 500.f, [](double, double) { return 100.f; });
    CHECK(rc.size() == 2 && rc[0].conflict && !rc[1].conflict);

    // altitude limit (FL95 by default): FL -> AMSL at the current QNH
    CHECK(set.maxFl == 95);
    NEAR(maxAltitudeMsl(95, 1013.25f), 2895.6, 0.5);
    NEAR(maxAltitudeMsl(95, 1000.f), 2895.6 - 13.25 * 8.3, 0.5);
    CHECK(std::isnan(maxAltitudeMsl(0, 1013.25f)));
    // FL95 does not touch the climb above SQUARE (1030 m)
    q.lat = 52.05; q.lon = 21.05; q.altMsl = 950; q.groundMsl = 100;
    q.maxAltMsl = maxAltitudeMsl(95, 1013.25f);
    r = planEscape(db, q, &set);
    CHECK(r.up.valid && !r.up.overLimit && r.best.kind == EscapeOption::Up);
    // a limit just at the zone top (2000 m): climbing above P would end above it -> not offered
    q.lon = 21.12;
    q.maxAltMsl = 2000;
    r = planEscape(db, q, &set);
    CHECK(!r.up.valid && r.up.overLimit && r.best.valid && r.best.kind != EscapeOption::Up);
    q.maxAltMsl = 2031;  // margin: the target (2030) must stay 30 m below the limit
    r = planEscape(db, q, &set);
    CHECK(!r.up.valid && r.up.overLimit);
    q.maxAltMsl = 2061;
    r = planEscape(db, q, &set);
    CHECK(r.up.valid && !r.up.overLimit);
    // route check: flying "up to 1000 m AGL" but the limit is 900 m AMSL (800 m AGL): ABOVE (floor 900 m AGL) is no conflict
    rc = checkRoute(db, path, &set, 0, 0, 1013.25f, 1000.f, [](double, double) { return 100.f; }, 900.f);
    CHECK(rc.size() == 2 && rc[0].conflict && !rc[1].conflict);
    // settings: the limit is stored in config.ini
    {
        Settings a;
        a.maxFl = 65;
        CHECK(a.save("/tmp/paranav_fl.ini"));
        Settings b2;
        CHECK(b2.load("/tmp/paranav_fl.ini") && b2.maxFl == 65);
    }
}

int main() {
    testFanet();
    testTopo();
    testFileXfer();
    testBlueFly();
    testGpsVario();
    testNmea();
    testGeo();
    testKalman();
    testWind();
    testAirspace();
    testLoggerAndCup();
    testFlightLog();
    testProfiles();
    testAnalysis();
    testFuelModel();
    testSettings();
    testTerrain();
    testFlight();
    testLandingQuestion();
    testAlerts();
    testEscape();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
