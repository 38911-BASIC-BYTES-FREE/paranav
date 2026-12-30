// Screen renderers. Everything is drawn from a read-only UiContext snapshot,
// so the same code runs on the device and in the desktop preview tool.
#pragma once
#include <cmath>
#include <string>
#include <vector>

#include "../airspace.h"
#include "../escape.h"
#include "../alerts.h"
#include "../flight.h"
#include "../settings.h"
#include "../terrain.h"
#include "../topo.h"
#include "../fanet.h"
#include "../flightlog.h"
#include "../analysis.h"
#include "../fuelmodel.h"
#include "../waypoints.h"
#include "canvas.h"

namespace ui {

enum ScreenId { SCR_FLIGHT = 0, SCR_MAP, SCR_TOPO, SCR_TRAFFIC, SCR_NAV, SCR_THERMAL, SCR_AIRSPACE, SCR_FUEL, SCR_SYSTEM, SCR_COUNT };
const char* screenName(ScreenId s);

struct SysInfo {
    int battPct = -1;
    float battV = 0;
    int battMa = 0;          // + charging, - discharging
    int battMinLeft = -1;
    bool charging = false;
    int chgStat = -1;        // charger: 0 not charging, 1 pre-charge, 2 fast (CC/CV), 3 done
    int battMinToFull = -1;
    int battRemMah = -1, battFullMah = -1;
    std::string battSource = "–";
    std::string i2cDevices;
    bool backlight = false;
    std::string lastCrash;
    // BlueFly (Bluetooth)
    int bfState = 0;          // 0 off, 1 scanning, 2 connecting, 3 connected, 4 error
    std::string bfError;
    std::string bfName;
    int bfRssi = 0, bfBattPct = -1;
    float bfBattV = 0;
    std::string bfFormat;
    // phone link (Android app)
    int phoneState = 0;       // 0 off, 1 waiting, 2 connected, 3 receiving
    float phoneProgress = 0;
    std::string phoneFile, phoneLast;
    bool sdOk = false;
    float sdFreeMb = 0;
    int airspaceZones = 0, airspacePoints = 0, activationEntries = -1;
    std::string airspaceFiles;    // "openflightmaps_ep.txt AIRAC 2613" (+ other files)
    // ParaNav Phone: own SYSTEM screen without the device hardware (SD card, I2C, USB, phone link)
    bool phone = false;
    std::string dataDir;
    uint32_t activationDate = 0;
    int waypoints = 0, routePoints = 0, terrainTiles = 0;
    int topoAreas = 0;            // background map areas on the SD card (/maps)
    std::string topoArea;         // area shown on the TOPO screen
    bool usbDisk = false;         // SD card handed over to the PC (USB mass storage)
    // FANET radio
    int fanetState = 0;           // 0 off, 1 receiving, 2 receiving + transmitting, 3 error
    std::string fanetErr, fanetId;
    uint32_t fanetTxCount = 0, fanetRxCount = 0;
    int fanetRssi = 0;
    bool fanetOnline = true;
    std::string gpsModule = "?";
    bool baroOk = false;
    uint32_t baroBlanked = 0, baroSpikes = 0;  // wired samples skipped during e-paper refresh / rejected as jumps
    bool recording = false;
    std::string logFile;
    std::string version = "0.1";
    int touchX = -1, touchY = -1;
    uint32_t freeHeapKb = 0, freePsramKb = 0;
    uint32_t psramFreeBlocks = 0;  // PSRAM fragmentation: number of free fragments (diagnostics)
    uint32_t renderMaxMs = 0;      // slowest screen redraw in the last 10 s (diagnostics)
    uint32_t gpsSentences = 0, gpsCsErr = 0;
    std::vector<std::string> loadErrors;
};

struct UiContext {
    const nav::NavState* nav = nullptr;
    const nav::Settings* set = nullptr;
    const nav::AirspaceDb* asp = nullptr;
    const std::vector<nav::AirspaceHit>* hits = nullptr;
    const nav::WaypointDb* wpts = nullptr;
    const nav::Route* route = nullptr;
    const nav::FlightComputer* fc = nullptr;
    nav::Terrain* terrain = nullptr;
    nav::TopoMap* topo = nullptr;     // background map tiles (may be null)
    nav::TopoView* topoView = nullptr;  // TOPO screen view state (kept between frames)
    const std::vector<nav::Traffic>* traffic = nullptr;  // FANET aircraft around (sorted: threat, distance)
    const nav::AlertManager* alerts = nullptr;
    const SysInfo* sys = nullptr;
    const nav::EscapeResult* escape = nullptr;  // airspace exit plan (escape screen)
    // last known GPS position (also from before the last power-off): the TOPO screen shows the map
    // there while waiting for a fix; NAN = unknown
    double lastLat = NAN, lastLon = NAN;
    const nav::FuelModel* fuel = nullptr;  // learned consumption of the active gear profile
};

void drawScreen(Canvas& c, ScreenId s, const UiContext& u);
void drawStatusBar(Canvas& c, ScreenId s, const UiContext& u, const char* titleOverride = nullptr);
void drawAlertBanner(Canvas& c, const UiContext& u, int alertId);
// "Inside airspace" alert has two touch buttons: 0 = lead me out, 1 = ignore, -1 = elsewhere
enum AlertButton { AB_NONE = -1, AB_ESCAPE = 0, AB_IGNORE = 1 };
AlertButton alertButtonAt(int alertId, int x, int y);
// Airspace exit screen ("lead me out"): fastest way out, ignoring the navigation target
void drawEscape(Canvas& c, const UiContext& u);
// "Landed?" question over the current screen (NavState::landingAsk): 0 = still flying, 1 = landed, -1 = elsewhere
void drawLandingAsk(Canvas& c, const UiContext& u);
int landingAskButtonAt(int x, int y);
// Route check result after a route is activated: zones crossed by the route
void drawRouteCheck(Canvas& c, const UiContext& u, const std::string& routeName,
                    const std::vector<nav::RouteConflict>& list);
// Flight summary after landing. With ask: also "how much fuel is left in the tank?" (value set with
// the buttons / keys, then SAVE or SKIP).
struct FuelAsk {
    bool active = false;
    float value = 0;   // pilot's reading [l]
    float est = 0;     // estimate (start - used)
    float startL = 0;  // tank level at takeoff
    float tankL = 14;
};
void drawSummary(Canvas& c, const UiContext& u, const FuelAsk* ask = nullptr);
enum SummaryButton { SB_NONE = -1, SB_M1 = 0, SB_M01, SB_P01, SB_P1, SB_SKIP, SB_SAVE };
SummaryButton summaryButtonAt(int x, int y);
// Yes / no card over a white screen (e.g. learned fuel flow proposal): 0 = no (left), 1 = yes, -1
void drawYesNo(Canvas& c, const UiContext& u, const std::string& title, const std::string& line1,
               const std::string& line2, const char* no, const char* yes);
int yesNoButtonAt(int x, int y);
void drawPowerHint(Canvas& c);
void drawTransferBanner(Canvas& c, const UiContext& u);  // file upload from the phone in progress  // "keep holding to power off" overlay
// topo != null: decorative map background around (lat, lon) - or the first map area's centre
void drawPowerOff(Canvas& c, const char* line1, const char* line2, nav::TopoMap* topo = nullptr, double lat = NAN,
                  double lon = NAN);

// ---- saved flight viewer (Menu > Saved flights)
struct FlightView {
    const nav::FlightLog* log = nullptr;
    std::string title;      // file name
    int z = 12;             // map zoom (Web Mercator, 5..14; tiles only where the SD maps have them)
    double cx = 0, cy = 0;  // view centre, global pixels at zoom z
    int cursor = -1;        // selected point (index into log->pts), -1 = none
    bool askDelete = false;
    bool mapMoved = false;  // set by zoom / move / fit: the whole map changed (full e-paper refresh)
    // zoom range for + / -: the map levels under the flight (one level below the lowest is drawn from
    // the next level at half size); without any map under the flight 5..14. zFloor: CAL / ALL may go
    // lower for a flight that does not fit (then without the map).
    bool mapUnder = false;
    int zMin = 5, zMax = 14, zFloor = 5;
    // panel tab: flight data / analysis (wind, airspeeds, phases, glide, fuel)
    bool showAnalysis = false;
    nav::FlightAnalysis an;
    float fuelUsedL = -1;  // from logs/flights.csv (-1 = not entered)
};
enum FlightViewAction { FV_NONE, FV_REDRAW, FV_CLOSE, FV_DELETE };
void flightViewSetMaps(FlightView& v, nav::TopoMap* topo);  // zoom range from the maps under the flight (call after log is set)
void flightViewFit(FlightView& v);                 // whole flight in the map window
bool flightViewZoom(FlightView& v, int dir);       // +1 in, -1 out (keeps the centre); false at the end of the range
// Touch: buttons, map (re-centre on the touched point), profile (select a point). FV_DELETE only
// from the confirmation card; the delete button opens that card (FV_REDRAW).
FlightViewAction flightViewTap(FlightView& v, int x, int y);
// Drag (phone): move the map by dx, dy screen pixels when the drag started on the map; false otherwise
bool flightViewPan(FlightView& v, int x, int y, int dx, int dy);
void drawFlightView(Canvas& c, const UiContext& u, const FlightView& v);
void drawFlightDeleteAsk(Canvas& c, const FlightView& v);  // part of drawFlightView (separate for the layout checker)
void drawBoot(Canvas& c, const std::vector<std::string>& lines, const char* version);

// Touch zones of the fuel screen buttons (for the input handler)
enum FuelButton { FB_NONE = -1, FB_MINUS = 0, FB_PLUS, FB_FULL, FB_ENGINE };
FuelButton fuelButtonAt(int x, int y);
// TOPO screen: touch zone -> +1 zoom in, -1 zoom out, 0 = not a zoom zone
int topoZoomTapAt(int x, int y);
// RUCH screen: row of the traffic list at (x, y) -> index into u.traffic, or -1
int trafficRowAt(const UiContext& u, int x, int y);
// Compact "traffic nearby" box drawn over any other screen (caution level)
void drawTrafficHint(Canvas& c, const UiContext& u);
// USB disk mode screen
void drawUsbDisk(Canvas& c, const UiContext& u, bool hostConnected);

// Question after USB power appears: what should the device do? Choices in screen order.
enum UsbChoice { UC_NAV = 0, UC_CHARGE, UC_FILES };
// files = offer "files" (a computer is connected); sel = highlighted choice;
// secondsLeft / def = automatic choice when nobody answers
void drawUsbAsk(Canvas& c, const UiContext& u, bool files, int sel, int secondsLeft, int def);
int usbAskButtonAt(int x, int y, bool files);  // touched choice or -1
// Static "charging" screen (navigation paused, radios off)
void drawCharging(Canvas& c, const UiContext& u);

// Formatting helpers
std::string fmtInt(float v, const char* invalid = "––");
std::string fmtSigned1(float v);
std::string fmtDistKm(float m);
std::string fmtDur(float sec, bool hm = true);
std::string fmtClock(uint32_t secOfDay);

}  // namespace ui
