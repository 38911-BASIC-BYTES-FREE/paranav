// ParaNav Phone: the LilyGO firmware program (src/main.cpp, unchanged) running on an Android phone.
// This file replaces the hardware: e-paper -> frame for the Java view, buttons / touch -> events
// from Java, GNSS module -> phone GPS (fed to the same NMEA parser), battery -> Android, NVS ->
// small file, BlueFlyVario -> Bluetooth LE in Java (bytes fed to the same parser as on the device).
// Radios that a phone does not have (FANET, wired barometer, USB drive) report "none".
#include <jni.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Arduino.h"
#include "Preferences.h"
#include "SD.h"
#include "Wire.h"
#include "bluefly.h"
#include "bluefly_ble.h"
#include "board.h"
#include "config.h"
#include "diag.h"
#include "esp_heap_caps.h"
#include "fanet_radio.h"
#include "gps.h"
#include "ms5611.h"
#include "phone_ble.h"
#include "ui/canvas.h"
#include "ui/keynames.h"
#include "usb_disk.h"
#include "fanet.h"
#include "filexfer.h"
#include "i18n.h"

void setup();  // src/main.cpp
void loop();

PhoneSerial Serial;
PhoneSD SD;
TwoWire Wire;

// ------------------------------------------------------------------ time, tasks
static const auto kT0 = std::chrono::steady_clock::now();
uint32_t millis() {
    return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - kT0).count();
}
uint32_t micros() {
    return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - kT0).count();
}
void delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void vTaskDelay(uint32_t ticks) { std::this_thread::sleep_for(std::chrono::milliseconds(ticks ? ticks : 1)); }
int xTaskCreatePinnedToCore(TaskFunction_t f, const char*, uint32_t, void* arg, int, TaskHandle_t* h, int) {
    std::thread(f, arg).detach();
    if (h) *h = nullptr;
    return 1;
}
size_t heap_caps_get_free_size(uint32_t) {
    long pages = sysconf(_SC_AVPHYS_PAGES), sz = sysconf(_SC_PAGE_SIZE);
    return pages > 0 && sz > 0 ? (size_t)std::min<long long>((long long)pages * sz, 0x7FFFFFFF) : 0;
}

// ------------------------------------------------------------------ Preferences (NVS)
bool Preferences::begin(const char* name, bool readOnly) {
    path_ = std::string(SD_MOUNT) + "/.prefs_" + name;
    ro_ = readOnly;
    dirty_ = false;
    kv_.clear();
    std::ifstream f(path_);
    std::string l;
    while (std::getline(f, l)) {
        size_t e = l.find('=');
        if (e != std::string::npos) kv_[l.substr(0, e)] = l.substr(e + 1);
    }
    return true;
}
void Preferences::end() {
    if (ro_ || !dirty_) return;
    std::ofstream f(path_);
    for (auto& p : kv_) f << p.first << "=" << p.second << "\n";
}
double Preferences::getDouble(const char* key, double def) {
    auto it = kv_.find(key);
    return it == kv_.end() ? def : std::atof(it->second.c_str());
}
size_t Preferences::putDouble(const char* key, double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.8f", v);
    kv_[key] = b;
    dirty_ = true;
    return 8;
}

// ------------------------------------------------------------------ shared state with Java
namespace {
std::mutex mtx;
std::deque<board::Event> events;
std::string nmea;                       // NMEA text made from the phone's GPS fixes
std::vector<uint32_t> frame;            // ARGB_8888 picture for the view (bytes R, G, B, A in memory)
std::atomic<uint32_t> frameSeq{0}, frameTaken{0};
std::atomic<bool> powerOffReq{false};
board::Battery batt;
int touchX = -1, touchY = -1;
int backlightPct = 0;
std::thread mainThread;
std::atomic<bool> started{false};
// BlueFlyVario (Bluetooth LE in Java): bytes -> parser -> samples for the sensor task
nav::BlueFlyParser bfParser;
std::deque<bluefly::Sample> bfSamples;
bluefly::Status bfStatus;
bool bfEnabled = false;
std::atomic<bool> bfReconnect{false};

uint8_t fb[ui::W * ui::H / 2];
std::string dataDirAbs;          // absolute data folder (the program itself uses relative paths)
uint8_t colour[ui::W * ui::H];  // ui::Canvas::colourPlane: warnings in red on the colour e-paper

// files from the app's own screens (airspace, routes ...): installed by the program like uploads
std::deque<nav::FileReceiver::Pending> pending;
std::deque<std::string> results;   // "OK END ..." / "ERR ..." for the app
std::string lastResult;
std::deque<int> requests;          // menu "Phone" -> app screens
// OGN traffic (internet) -> FANET packets for the program's traffic list
std::deque<fanet::Rx> ognRx;
bool ognWanted = false;
fanet::Status ognStatus;
std::vector<uint32_t> ognNamed;    // addresses whose name packet was sent


void nmeaAdd(const char* body) {
    uint8_t cs = 0;
    for (const char* p = body; *p; p++) cs ^= (uint8_t)*p;
    char b[160];
    std::snprintf(b, sizeof b, "$%s*%02X\r\n", body, cs);
    nmea += b;
}
std::string coord(double v, bool lat) {
    double a = std::fabs(v);
    int d = (int)a;
    double m = (a - d) * 60.0;
    char b[32];
    if (lat) std::snprintf(b, sizeof b, "%02d%07.4f,%c", d, m, v >= 0 ? 'N' : 'S');
    else std::snprintf(b, sizeof b, "%03d%07.4f,%c", d, m, v >= 0 ? 'E' : 'W');
    return b;
}
}  // namespace

// ------------------------------------------------------------------ board (display, input, battery, card)
namespace board {
bool displayInit(int) {
    ui::Canvas::colourPlane = colour;
    return true;
}
uint8_t* framebuffer() { return fb; }
void displayUpdate(bool) {
    std::vector<uint32_t> px((size_t)ui::W * ui::H);
    for (int y = 0; y < ui::H; y++)
        for (int x = 0; x < ui::W; x++) {
            uint8_t b = fb[y * (ui::W / 2) + x / 2];
            uint32_t g = (x & 1) ? (b >> 4) : (b & 0xF);  // 0 black .. 15 white
            uint32_t v = g * 17u, out;
            if (colour[(size_t)y * ui::W + x] == ui::COL_RED) {
                // black -> strong red, white stays white (white text on a red card), greys in between
                uint32_t r = 205 + (255 - 205) * g / 15, gb = 255 * g / 15;
                out = 0xFF000000u | (gb << 16) | (gb << 8) | r;  // bytes R G B A: Bitmap.copyPixelsFromBuffer order
            } else {
                out = 0xFF000000u | (v << 16) | (v << 8) | v;
            }
            px[(size_t)y * ui::W + x] = out;
        }
    std::lock_guard<std::mutex> l(mtx);
    frame.swap(px);
    frameSeq++;
}
int displayTemperature() { return 20; }
void inputStart(bool) {}
void inputSetFlip(bool) {}
bool inputGet(Event& e) {
    std::lock_guard<std::mutex> l(mtx);
    if (events.empty()) return false;
    e = events.front();
    events.pop_front();
    return true;
}
void lastTouch(int& x, int& y) {
    std::lock_guard<std::mutex> l(mtx);
    x = touchX;
    y = touchY;
}
bool batteryInit() { return true; }
Battery batteryRead() {
    std::lock_guard<std::mutex> l(mtx);
    return batt;
}
bool baroBlanked() { return false; }
bool usbPowered() { return false; }  // no USB modes on the phone
bool powerOff() {
    powerOffReq = true;  // the activity closes the app
    for (;;) delay(1000);
}
void backlight(int percent) { backlightPct = percent; }
std::string i2cScan() { return "–"; }
bool sdInit() {
    mkdir(SD_MOUNT, 0775);
    for (const char* d : {"/airspace", "/waypoints", "/route", "/terrain", "/maps", "/logs"})
        mkdir((std::string(SD_MOUNT) + d).c_str(), 0775);
    return access(SD_MOUNT, W_OK) == 0;
}
float sdFreeMb() {
    struct statvfs s;
    if (statvfs(SD_MOUNT, &s) != 0) return 0;
    return (float)((double)s.f_bavail * s.f_frsize / (1024.0 * 1024.0));
}
}  // namespace board

// ------------------------------------------------------------------ GNSS: phone fixes through the NMEA parser
bool GpsModule::begin() {
    name_ = "Android";
    return true;
}
bool GpsModule::poll() {
    std::string s;
    {
        std::lock_guard<std::mutex> l(mtx);
        s.swap(nmea);
    }
    bool epoch = false;
    for (char c : s) epoch |= parser_.feed(c);
    return epoch;
}

// ------------------------------------------------------------------ wired barometer: none on a phone
bool MS5611::begin(TwoWire&) {
    ok_ = false;
    return false;
}
bool MS5611::poll() { return false; }

// ------------------------------------------------------------------ BlueFlyVario (Bluetooth LE done in Java)
namespace bluefly {
void begin(bool enabled) { setEnabled(enabled); }
void setEnabled(bool on) {
    std::lock_guard<std::mutex> l(mtx);
    bfEnabled = on;
    bfStatus.state = on ? State::Scanning : State::Off;
}
void reconnect() { bfReconnect = true; }
void retryStack() { bfReconnect = true; }
bool getSample(Sample& s) {
    std::lock_guard<std::mutex> l(mtx);
    if (bfSamples.empty()) return false;
    s = bfSamples.front();
    bfSamples.pop_front();
    return true;
}
Status status() {
    std::lock_guard<std::mutex> l(mtx);
    return bfStatus;
}
}  // namespace bluefly

// ------------------------------------------------------------------ not on a phone
// "phone link" = the app's own screens: their files are installed by the program's normal code
namespace phone {
void setEnabled(bool) {}
bool enabled() { return false; }
void setupServer() {}
void tick() {}
bool busy() { return false; }
Status status() {
    Status s;
    std::lock_guard<std::mutex> l(mtx);
    s.last = lastResult;
    return s;
}
bool takePending(nav::FileReceiver::Pending& p) {
    std::lock_guard<std::mutex> l(mtx);
    if (pending.empty()) return false;
    p = pending.front();
    pending.pop_front();
    return true;
}
void notify(const std::string& s) {
    std::lock_guard<std::mutex> l(mtx);
    results.push_back(s);
}
void setLastResult(const std::string& s) {
    std::lock_guard<std::mutex> l(mtx);
    lastResult = s;
}
}  // namespace phone

const char* phoneDataDir() { return dataDirAbs.c_str(); }

// menu "Phone" (main.cpp)
void phoneRequest(int what) {
    std::lock_guard<std::mutex> l(mtx);
    requests.push_back(what);
}

// No FANET radio on a phone: "FANET on" = traffic from the OGN network over the internet (receive only)
namespace fanet {
void begin() {}
void configure(const Config& c) {
    std::lock_guard<std::mutex> l(mtx);
    ognWanted = c.rx;
}
void setOwn(const OwnTx&) {}  // the phone does not transmit
bool getRx(Rx& r) {
    std::lock_guard<std::mutex> l(mtx);
    if (ognRx.empty()) return false;
    r = ognRx.front();
    ognRx.pop_front();
    return true;
}
Status status() {
    std::lock_guard<std::mutex> l(mtx);
    Status s = ognStatus;
    if (!ognWanted) s.state = 0;
    return s;
}
}  // namespace fanet

namespace usbdisk {
bool supported() { return false; }
void init() {}
bool start() { return false; }
void stop() {}
bool active() { return false; }
bool hostConnected() { return false; }
bool takeEjected() { return false; }
const char* lastError() { return "–"; }
}  // namespace usbdisk

namespace diag {
static Boot gBoot;
const Boot& begin() { return gBoot; }
const Boot& boot() { return gBoot; }
const char* reasonText(int) { return "–"; }
void crumb(const char* s) { __android_log_print(ANDROID_LOG_DEBUG, "ParaNav", "> %s", s); }
void tick(const Snapshot&) {}
std::string writeReports(const char*, const char*) { return ""; }
void noteShutdown(const char*) {}
}  // namespace diag

// ------------------------------------------------------------------ JNI: pl.paranav.phone.Core
extern "C" {

JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_start(JNIEnv* env, jclass, jstring dir) {
    if (started.exchange(true)) return;
    const char* d = env->GetStringUTFChars(dir, nullptr);
    dataDirAbs = d;
    env->ReleaseStringUTFChars(dir, d);
    mkdir(dataDirAbs.c_str(), 0775);
    if (chdir(dataDirAbs.c_str()) != 0) __android_log_print(ANDROID_LOG_ERROR, "ParaNav", "chdir %s failed", dataDirAbs.c_str());
    batt.ok = true;
    batt.source = "Android";
    ui::Canvas::textFilter = ui::phoneKeyNames;
    mainThread = std::thread([] {
        setup();
        for (;;) loop();
    });
    mainThread.detach();
}

JNIEXPORT jint JNICALL Java_pl_paranav_phone_Core_width(JNIEnv*, jclass) { return ui::W; }
JNIEXPORT jint JNICALL Java_pl_paranav_phone_Core_height(JNIEnv*, jclass) { return ui::H; }
JNIEXPORT jstring JNICALL Java_pl_paranav_phone_Core_dataDir(JNIEnv* env, jclass) { return env->NewStringUTF(dataDirAbs.c_str()); }

// copies the newest picture into out (ARGB_8888, width x height); false = nothing new
JNIEXPORT jboolean JNICALL Java_pl_paranav_phone_Core_frame(JNIEnv* env, jclass, jobject out) {
    uint32_t seq = frameSeq;
    if (seq == frameTaken) return JNI_FALSE;
    void* p = env->GetDirectBufferAddress(out);
    if (!p || env->GetDirectBufferCapacity(out) < (jlong)ui::W * ui::H * 4) return JNI_FALSE;
    std::lock_guard<std::mutex> l(mtx);
    if (frame.size() != (size_t)ui::W * ui::H) return JNI_FALSE;
    std::memcpy(p, frame.data(), frame.size() * 4);
    frameTaken = seq;
    return JNI_TRUE;
}

// buttons: 1 KEY short, 2 KEY long, 3 BOOT short, 4 BOOT long
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_key(JNIEnv*, jclass, jint ev) {
    board::Event e;
    e.type = ev == 1 ? board::Ev::KeyShort : ev == 2 ? board::Ev::KeyLong : ev == 3 ? board::Ev::BootShort
             : ev == 4 ? board::Ev::BootLong : board::Ev::None;
    if (e.type == board::Ev::None) return;
    std::lock_guard<std::mutex> l(mtx);
    events.push_back(e);
}

// touch in screen coordinates (0..W-1, 0..H-1)
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_tap(JNIEnv*, jclass, jint x, jint y) {
    board::Event e;
    e.type = board::Ev::Tap;
    e.x = (int16_t)x;
    e.y = (int16_t)y;
    std::lock_guard<std::mutex> l(mtx);
    touchX = x;
    touchY = y;
    events.push_back(e);
}

// one GPS fix from Android -> GGA + RMC sentences for the firmware's NMEA parser
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_gps(JNIEnv*, jclass, jdouble lat, jdouble lon, jdouble altMsl, jfloat speedMs,
                                                    jfloat bearing, jboolean hasBearing, jfloat accuracyM, jint sats, jlong utcMs) {
    time_t t = (time_t)(utcMs / 1000);
    struct tm tm;
    gmtime_r(&t, &tm);
    char hms[16], dmy[8], b[160];
    std::snprintf(hms, sizeof hms, "%02d%02d%02d.%02d", tm.tm_hour, tm.tm_min, tm.tm_sec, (int)(utcMs % 1000) / 10);
    std::snprintf(dmy, sizeof dmy, "%02d%02d%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year % 100);
    float hdop = std::max(0.5f, std::min(50.f, accuracyM / 5.f));  // Android gives accuracy in metres
    std::string la = coord(lat, true), lo = coord(lon, false);
    std::snprintf(b, sizeof b, "GPGGA,%s,%s,%s,1,%02d,%.1f,%.1f,M,0.0,M,,", hms, la.c_str(), lo.c_str(), std::max(4, (int)sats),
                  hdop, altMsl);
    std::string gga = b;
    char crs[16] = "";
    if (hasBearing) std::snprintf(crs, sizeof crs, "%.1f", bearing);
    std::snprintf(b, sizeof b, "GPRMC,%s,A,%s,%s,%.2f,%s,%s,,,A", hms, la.c_str(), lo.c_str(), speedMs * 3.6 / 1.852, crs, dmy);
    std::lock_guard<std::mutex> l(mtx);
    if (nmea.size() > 4096) nmea.clear();  // the program is not reading (should not happen)
    nmeaAdd(gga.c_str());
    nmeaAdd(b);
}

JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_battery(JNIEnv*, jclass, jint pct, jboolean charging, jfloat volts) {
    std::lock_guard<std::mutex> l(mtx);
    batt.ok = pct >= 0;
    batt.pct = pct;
    batt.volts = volts;
    batt.charging = charging;
    batt.chgStat = charging ? (pct >= 100 ? 3 : 2) : 0;
}

// true once the menu item "power off" was used: the activity closes the app
JNIEXPORT jboolean JNICALL Java_pl_paranav_phone_Core_powerOffRequested(JNIEnv*, jclass) { return powerOffReq ? JNI_TRUE : JNI_FALSE; }

// BlueFlyVario: is it switched on in the menu (Java then scans / connects)
JNIEXPORT jboolean JNICALL Java_pl_paranav_phone_Core_blueflyWanted(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(mtx);
    return bfEnabled ? JNI_TRUE : JNI_FALSE;
}
// true once after "reconnect" was chosen in the menu
JNIEXPORT jboolean JNICALL Java_pl_paranav_phone_Core_blueflyReconnect(JNIEnv*, jclass) {
    return bfReconnect.exchange(false) ? JNI_TRUE : JNI_FALSE;
}
// state from Java: 0 off, 1 scanning, 2 connecting, 3 connected, 4 error
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_blueflyState(JNIEnv* env, jclass, jint state, jstring name, jint rssi, jstring err) {
    const char* n = name ? env->GetStringUTFChars(name, nullptr) : nullptr;
    const char* er = err ? env->GetStringUTFChars(err, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> l(mtx);
        bfStatus.state = (bluefly::State)state;
        bfStatus.name = n ? n : "";
        bfStatus.rssi = rssi;
        bfStatus.error = er ? er : "";
    }
    if (n) env->ReleaseStringUTFChars(name, n);
    if (er) env->ReleaseStringUTFChars(err, er);
}
// bytes received from the BlueFly (Nordic UART TX characteristic)
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_blueflyData(JNIEnv* env, jclass, jbyteArray data) {
    jsize n = env->GetArrayLength(data);
    std::vector<jbyte> b(n);
    env->GetByteArrayRegion(data, 0, n, b.data());
    std::lock_guard<std::mutex> l(mtx);
    for (jbyte c : b) {
        if (!bfParser.feed((char)c)) continue;
        const auto& smp = bfParser.sample();
        if (smp.kind == nav::BlueFlyParser::Kind::None) continue;
        bluefly::Sample s;
        s.kind = smp.kind;
        s.value = smp.kind == nav::BlueFlyParser::Kind::Pressure ? smp.pressureHpa : smp.altStd;
        s.micros = micros();
        bfSamples.push_back(s);
        if (bfSamples.size() > 200) bfSamples.pop_front();
        bfStatus.lastDataMs = millis();
    }
    bfStatus.batteryPct = bfParser.batteryPct();
    bfStatus.batteryV = bfParser.batteryVolts();
    bfStatus.tempC = bfParser.temperatureC();
    bfStatus.format = bfParser.format();
    bfStatus.lines = bfParser.lines();
}

// gestures: type 1 swipe, 2 zoom (pinch), 3 pan (drag)
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_gesture(JNIEnv*, jclass, jint type, jint x, jint y, jint dx, jint dy) {
    board::Event e;
    e.type = type == 1 ? board::Ev::Swipe : type == 2 ? board::Ev::Zoom : type == 3 ? board::Ev::Pan : board::Ev::None;
    if (e.type == board::Ev::None) return;
    e.x = (int16_t)x;
    e.y = (int16_t)y;
    e.dx = (int16_t)std::max(-32000, std::min(32000, (int)dx));
    e.dy = (int16_t)std::max(-32000, std::min(32000, (int)dy));
    std::lock_guard<std::mutex> l(mtx);
    // drags come in many small steps: merge with a waiting one
    if (e.type == board::Ev::Pan && !events.empty() && events.back().type == board::Ev::Pan) {
        events.back().dx += e.dx;
        events.back().dy += e.dy;
        return;
    }
    events.push_back(e);
}

// a file from the app's screens (already written to tmpPath): kind as in uploads (airspace, waypoints,
// activations, route, profiles, reload); flags 1 = replace, 2 = activate
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_installFile(JNIEnv* env, jclass, jstring kind, jstring name, jstring tmp, jint flags) {
    nav::FileReceiver::Pending p;
    auto str = [&](jstring j) {
        const char* c = env->GetStringUTFChars(j, nullptr);
        std::string r = c ? c : "";
        if (c) env->ReleaseStringUTFChars(j, c);
        return r;
    };
    p.kind = str(kind);
    p.name = str(name);
    p.tmpPath = str(tmp);
    p.replace = flags & 1;
    p.activate = flags & 2;
    std::lock_guard<std::mutex> l(mtx);
    pending.push_back(p);
}
// result of an installed file ("OK END ..." / "ERR ...") or null
JNIEXPORT jstring JNICALL Java_pl_paranav_phone_Core_takeResult(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> l(mtx);
    if (results.empty()) return nullptr;
    std::string r = results.front();
    results.pop_front();
    return env->NewStringUTF(r.c_str());
}
// menu "Phone": which app screen to open (0 = none)
JNIEXPORT jint JNICALL Java_pl_paranav_phone_Core_takeRequest(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(mtx);
    if (requests.empty()) return 0;
    int r = requests.front();
    requests.pop_front();
    return r;
}
// language of the program (0 pl, 1 en) for the app's own screens
JNIEXPORT jint JNICALL Java_pl_paranav_phone_Core_lang(JNIEnv*, jclass) { return nav::langEn() ? 1 : 0; }

// OGN (internet): wanted = FANET switched on in the menu
JNIEXPORT jboolean JNICALL Java_pl_paranav_phone_Core_ognWanted(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(mtx);
    return ognWanted ? JNI_TRUE : JNI_FALSE;
}
// state for the SYSTEM screen: 0 off, 1 receiving, 3 error
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_ognState(JNIEnv* env, jclass, jint state, jstring err, jint count) {
    const char* e = err ? env->GetStringUTFChars(err, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> l(mtx);
        ognStatus.state = state;
        ognStatus.err = e ? e : "";
        ognStatus.rx = (uint32_t)count;
    }
    if (e) env->ReleaseStringUTFChars(err, e);
}
// one aircraft position from OGN -> FANET tracking (+ name once) packets for the traffic list
JNIEXPORT void JNICALL Java_pl_paranav_phone_Core_ognTraffic(JNIEnv* env, jclass, jint addr, jdouble lat, jdouble lon, jfloat altM,
                                                           jfloat speedKmh, jfloat climbMs, jfloat headingDeg, jint aircraft,
                                                           jint ageMs, jstring name) {
    nav::FanetOwn o;
    o.lat = lat;
    o.lon = lon;
    o.altM = altM;
    o.speedKmh = speedKmh;
    o.climbMs = climbMs;
    o.headingDeg = headingDeg;
    o.aircraft = (uint8_t)aircraft;
    o.online = true;
    fanet::Rx r;
    r.len = (uint8_t)nav::fanetEncodeTracking(r.data, sizeof r.data, (uint32_t)addr, o);
    r.ms = millis() - (uint32_t)std::max(0, (int)ageMs);
    r.rssi = 0;
    std::string nm;
    if (name) {
        const char* c = env->GetStringUTFChars(name, nullptr);
        nm = c ? c : "";
        if (c) env->ReleaseStringUTFChars(name, c);
    }
    std::lock_guard<std::mutex> l(mtx);
    if (r.len) ognRx.push_back(r);
    if (!nm.empty() && std::find(ognNamed.begin(), ognNamed.end(), (uint32_t)addr) == ognNamed.end()) {
        fanet::Rx n;
        n.len = (uint8_t)nav::fanetEncodeName(n.data, sizeof n.data, (uint32_t)addr, nm);
        n.ms = r.ms;
        if (n.len) ognRx.push_back(n);
        ognNamed.push_back((uint32_t)addr);
    }
    while (ognRx.size() > 400) ognRx.pop_front();
}

}  // extern "C"
