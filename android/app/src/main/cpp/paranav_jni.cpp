// ParaNav flight computer on an Android phone (prototype for e-paper phones such as the Bigme
// HiBreak Pro). The same navcore library as the LilyGO firmware: data loading, flight computer,
// airspace check and the screens (drawn at 960 x 540, scaled up by the Java side).
// Java side: pl.paranav.uploader.FlightActivity / NativeCore.
#include <jni.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <string>
#include <vector>

#include "airspace.h"
#include "alerts.h"
#include "flight.h"
#include "fuelmodel.h"
#include "i18n.h"
#include "profiles.h"
#include "settings.h"
#include "terrain.h"
#include "topo.h"
#include "ui/canvas.h"
#include "ui/screens.h"
#include "waypoints.h"

using namespace nav;

namespace {

struct Core {
    std::string root;  // like the SD card of the device
    Settings set;
    AirspaceDb asp;
    std::vector<AirspaceHit> hits;
    WaypointDb wpts;
    Route route;
    Terrain terrain;
    TopoMap topo;
    TopoView topoView;
    AlertManager alerts;
    ui::SysInfo sys;
    FuelModel fuel;
    std::unique_ptr<FlightComputer> fc;
    std::vector<uint8_t> fb, last;  // 4-bit frame buffers (current / last sent to Java)
    int screen = ui::SCR_NAV;
    uint32_t seq = 0;
    BaroSnapshot baro;  // from a Bluetooth barometer later; not ok = GPS altitude
    uint32_t lastGpsS = 0;
};

Core* g = nullptr;

bool endsWith(const std::string& s, const char* e) {
    size_t n = std::strlen(e);
    return s.size() >= n && strcasecmp(s.c_str() + s.size() - n, e) == 0;
}

void loadData(Core& c) {
    const std::string& r = c.root;
    c.sys.loadErrors.clear();
    c.set.load((r + "/config.ini").c_str());
    setLang(c.set.lang == "en" ? Lang::EN : Lang::PL);
    c.asp.clear();
    if (DIR* d = opendir((r + "/airspace").c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n[0] == '.' || !endsWith(n, ".txt") || strcasecmp(n.c_str(), "activations.txt") == 0) continue;
            if (c.asp.loadOpenAir((r + "/airspace/" + n).c_str()) <= 0)
                c.sys.loadErrors.push_back(TR("Strefy: brak danych w ", "Airspace: no data in ") + n);
        }
        closedir(d);
    }
    c.sys.activationEntries = c.asp.loadActivations((r + "/airspace/activations.txt").c_str());
    c.sys.activationDate = c.asp.activationDate();
    c.sys.airspaceZones = (int)c.asp.zones().size();
    c.sys.airspacePoints = (int)c.asp.pointCount();
    c.wpts.clear();
    c.wpts.loadDir((r + "/waypoints").c_str());
    c.sys.waypoints = (int)c.wpts.all().size();
    // route: the one chosen on the device (routeFile), else the first .cup
    c.route = Route{};
    std::vector<std::string> cups;
    if (DIR* d = opendir((r + "/route").c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n[0] != '.' && endsWith(n, ".cup")) cups.push_back(n);
        }
        closedir(d);
    }
    std::sort(cups.begin(), cups.end());
    std::string want;
    for (auto& n : cups)
        if (n == c.set.routeFile) want = n;
    if (want.empty() && !cups.empty()) want = cups.front();
    if (!want.empty()) c.route.loadCup((r + "/route/" + want).c_str());
    c.sys.routePoints = (int)c.route.pts.size();
    c.terrain.setDir((r + "/terrain").c_str());
    c.sys.terrainTiles = c.terrain.countTiles();
    auto profiles = loadProfiles((r + "/profiles.ini").c_str());
    const GearProfile* gp = findProfile(profiles, c.set.profile);
    if (gp) applyProfile(*gp, c.set);
    c.fuel = fitFuel(loadRecords((r + "/logs/flights.csv").c_str()), c.set.profile, gp ? gp->fuelLph : c.set.fuelFlowLph);
    c.topo.setDir((r + "/maps").c_str());
    c.sys.topoAreas = c.topo.scan();
    if (c.topo.errors()) c.sys.loadErrors.push_back(TR("Mapy: ", "Maps: ") + c.topo.lastError());
    c.topoView.valid = false;
    c.sys.sdOk = true;
    c.sys.gpsModule = "Android";
}

void afterUpdate(Core& c) {
    const NavState& n = c.fc->state();
    if (n.fix && !c.asp.zones().empty()) {
        AirspaceDb::Query q{n.lat, n.lon, n.altMsl, n.groundMsl, c.set.qnhHpa, n.trackDeg, n.gsKmh / 3.6f, n.utcSec};
        q.horizWarnS = c.set.asHorizWarnS;
        q.horizWarnM = c.set.asHorizWarnM;
        q.vertWarnM = c.set.asVertWarnM;
        q.dateYmd = n.dateYmd;
        c.hits = c.asp.check(q, &c.set);
    }
    int ai = n.fix ? c.topo.areaFor(n.lat, n.lon) : -1;
    c.sys.topoArea = ai >= 0 ? c.topo.areas()[ai].title : "";
}

// screens a phone shows (no FANET radio: no traffic screen)
const ui::ScreenId kScreens[] = {ui::SCR_FLIGHT, ui::SCR_MAP, ui::SCR_TOPO, ui::SCR_NAV, ui::SCR_THERMAL,
                                 ui::SCR_AIRSPACE, ui::SCR_FUEL, ui::SCR_SYSTEM};
constexpr int kNScreens = sizeof(kScreens) / sizeof(kScreens[0]);

int screenIndex(int s) {
    for (int i = 0; i < kNScreens; i++)
        if (kScreens[i] == s) return i;
    return 0;
}

std::string jstr(JNIEnv* env, jstring s) {
    const char* p = env->GetStringUTFChars(s, nullptr);
    std::string r = p ? p : "";
    if (p) env->ReleaseStringUTFChars(s, p);
    return r;
}

}  // namespace

extern "C" {

// root: folder with the SD card content (config.ini, airspace/, maps/, terrain/ ...)
JNIEXPORT void JNICALL Java_pl_paranav_uploader_NativeCore_init(JNIEnv* env, jclass, jstring root) {
    delete g;
    g = new Core();
    g->root = jstr(env, root);
    g->fb.assign(ui::W * ui::H / 2, 0xFF);
    loadData(*g);
    g->fc.reset(new FlightComputer(g->set));
    g->fc->setTerrain(&g->terrain);
    g->fc->setWaypoints(&g->wpts);
    g->fc->setRoute(&g->route);
}

// one GPS epoch from Android (LocationManager); utcMs = fix time, uptimeS = seconds since start
JNIEXPORT void JNICALL Java_pl_paranav_uploader_NativeCore_gps(JNIEnv*, jclass, jdouble lat, jdouble lon, jdouble altMsl,
                                                              jfloat speedMs, jfloat bearing, jboolean hasBearing,
                                                              jfloat accuracyM, jint sats, jlong utcMs, jint uptimeS) {
    if (!g) return;
    GpsFix f;
    f.valid = true;
    f.quality = 1;
    f.sats = (uint8_t)std::max(0, std::min(99, (int)sats));
    f.hdop = std::max(0.5f, accuracyM / 5.f);  // rough: Android gives accuracy in metres
    f.lat = lat;
    f.lon = lon;
    f.altMsl = (float)altMsl;
    f.speedKmh = speedMs * 3.6f;
    f.courseDeg = bearing;
    f.courseValid = hasBearing;
    time_t t = (time_t)(utcMs / 1000);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    f.year = (uint16_t)(tmv.tm_year + 1900);
    f.month = (uint8_t)(tmv.tm_mon + 1);
    f.day = (uint8_t)tmv.tm_mday;
    f.hour = (uint8_t)tmv.tm_hour;
    f.minute = (uint8_t)tmv.tm_min;
    f.second = (uint8_t)tmv.tm_sec;
    f.millis = (uint16_t)(utcMs % 1000);
    f.seq = ++g->seq;
    g->fc->update(f, g->baro, (uint32_t)uptimeS);
    g->lastGpsS = (uint32_t)uptimeS;
    afterUpdate(*g);
}

// once a second: keeps timers running without GPS (no fix for 2 s)
JNIEXPORT void JNICALL Java_pl_paranav_uploader_NativeCore_tick(JNIEnv*, jclass, jint uptimeS, jint battPct, jboolean charging) {
    if (!g) return;
    g->sys.battPct = battPct;
    g->sys.chgStat = charging ? 2 : 0;
    if ((uint32_t)uptimeS > g->lastGpsS + 1) g->fc->updateNoGps(g->baro, (uint32_t)uptimeS);
}

// keys: 0 = next screen (KEY / volume up), 1 = previous screen (BOOT / volume down)
JNIEXPORT void JNICALL Java_pl_paranav_uploader_NativeCore_key(JNIEnv*, jclass, jint k) {
    if (!g) return;
    int i = screenIndex(g->screen);
    i = k == 0 ? (i + 1) % kNScreens : (i + kNScreens - 1) % kNScreens;
    g->screen = kScreens[i];
}

JNIEXPORT jint JNICALL Java_pl_paranav_uploader_NativeCore_width(JNIEnv*, jclass) { return ui::W; }
JNIEXPORT jint JNICALL Java_pl_paranav_uploader_NativeCore_height(JNIEnv*, jclass) { return ui::H; }

// Draws the current screen into a direct ByteBuffer (ARGB_8888, W x H). Returns false when the
// picture did not change (no e-paper refresh needed).
JNIEXPORT jboolean JNICALL Java_pl_paranav_uploader_NativeCore_render(JNIEnv* env, jclass, jobject out) {
    if (!g) return JNI_FALSE;
    ui::Canvas c(g->fb.data());
    ui::UiContext u;
    u.nav = &g->fc->state();
    u.set = &g->set;
    u.asp = &g->asp;
    u.hits = &g->hits;
    u.wpts = &g->wpts;
    u.route = &g->route;
    u.fc = g->fc.get();
    u.terrain = &g->terrain;
    u.topo = &g->topo;
    u.topoView = &g->topoView;
    u.alerts = &g->alerts;
    u.sys = &g->sys;
    u.fuel = &g->fuel;
    ui::drawScreen(c, (ui::ScreenId)g->screen, u);
    if (g->fb == g->last) return JNI_FALSE;
    g->last = g->fb;
    uint32_t* px = (uint32_t*)env->GetDirectBufferAddress(out);
    if (!px || env->GetDirectBufferCapacity(out) < (jlong)ui::W * ui::H * 4) return JNI_FALSE;
    for (int y = 0; y < ui::H; y++)
        for (int x = 0; x < ui::W; x++) {
            uint8_t b = g->fb[y * (ui::W / 2) + x / 2];
            uint32_t v = ((x & 1) ? (b >> 4) : (b & 0xF)) * 17u;
            // ARGB_8888 in memory (little endian): R, G, B, A bytes
            px[y * ui::W + x] = 0xFF000000u | (v << 16) | (v << 8) | v;
        }
    return JNI_TRUE;
}

}  // extern "C"
