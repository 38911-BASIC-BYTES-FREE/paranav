#include "screens.h"
#include "../yield.h"
#include "../i18n.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ui {

using nav::NavState;

// ------------------------------------------------------------------ formatting
std::string fmtInt(float v, const char* invalid) {
    if (std::isnan(v)) return invalid;
    char b[16];
    std::snprintf(b, sizeof b, "%d", (int)std::lround(v));
    return b;
}
std::string fmtSigned1(float v) {
    if (std::isnan(v)) return "––";
    char b[16];
    if (std::fabs(v) < 0.05f) v = 0;
    std::snprintf(b, sizeof b, "%+.1f", (double)v);
    return b;
}
std::string fmtDistKm(float m) {
    if (std::isnan(m)) return "––";
    char b[16];
    float km = m / 1000.f;
    if (km < 9.95f) std::snprintf(b, sizeof b, "%.1f", (double)km);
    else std::snprintf(b, sizeof b, "%d", (int)std::lround(km));
    return b;
}
std::string fmtDur(float sec, bool hm) {
    if (std::isnan(sec) || sec < 0) return "––";
    char b[16];
    int s = (int)std::lround(sec);
    if (hm) std::snprintf(b, sizeof b, "%d:%02d", s / 3600, (s / 60) % 60);
    else std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}
std::string fmtClock(uint32_t sec) {
    char b[8];
    sec %= 86400;
    std::snprintf(b, sizeof b, "%02u:%02u", (unsigned)(sec / 3600), (unsigned)((sec / 60) % 60));
    return b;
}
static std::string fmtDeg(float d) {
    char b[8];
    std::snprintf(b, sizeof b, "%03d°", ((int)std::lround(d) + 360) % 360);
    return b;
}
static std::string trunc(const std::string& s, const Font& f, int maxW) {
    if (Canvas::textWidth(s.c_str(), f) <= maxW) return s;
    std::string r = s;
    while (!r.empty() && Canvas::textWidth((r + "…").c_str(), f) > maxW) {
        // drop last UTF-8 char
        size_t i = r.size() - 1;
        while (i > 0 && ((unsigned char)r[i] & 0xC0) == 0x80) i--;
        r.erase(i);
    }
    return r + ".";
}

const char* screenName(ScreenId s) {
    const char* n[] = {TR("LOT", "FLIGHT"), TR("MAPA", "MAP"), "TOPO", TR("RUCH", "TRAFFIC"), TR("NAWIGACJA", "NAV"), TR("TERMIKA", "THERMAL"), TR("STREFY", "AIRSPACE"), TR("PALIWO", "FUEL"), "SYSTEM"};
    return (s >= 0 && s < SCR_COUNT) ? n[s] : "";
}

static uint32_t localSec(const UiContext& u) {
    int t = (int)u.nav->utcSec + u.set->tzOffsetMin * 60;
    return (uint32_t)((t % 86400 + 86400) % 86400);
}

static void label(Canvas& c, int x, int y, const char* s, Align a = LEFT) { c.text(x, y, s, font_s, BLACK, a); }

// Visual style: content grouped in rounded "cards" (2 px frame, 6 px gaps), pure black and white
// (grey does not survive the fast DU refresh). Coordinates are inclusive corners.
static constexpr int kCardR = 12;
static void card(Canvas& c, int x0, int y0, int x1, int y1) { c.roundRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, kCardR, BLACK, 2); }
// Black rounded bar with centred white text (warnings inside cards)
static void pill(Canvas& c, int x0, int y0, int x1, int y1, const char* s, const Font& f = font_sb) {
    PenScope red(COL_RED);  // warnings only (W STREFIE, WRACAJ...) - red on the colour phone screen
    c.fillRoundRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, (y1 - y0 + 1) / 2, BLACK);
    c.textInBox((x0 + x1) / 2, y0, y1 - y0 + 1, s, f, WHITE, CENTER);
}

static const char* srcSuffix(nav::AltSource s) {
    switch (s) {
        case nav::AltSource::BlueFly: return "  BlueFly";
        case nav::AltSource::Gps: return "  (GPS)";
        default: return "";
    }
}

// value + unit, right aligned at xr
static void valueUnit(Canvas& c, int xr, int base, const std::string& v, const Font& f, const char* unit) {
    int uw = unit && *unit ? Canvas::textWidth(unit, font_sb) + 6 : 0;
    c.text(xr - uw, base, v, f, BLACK, RIGHT);
    if (uw) c.text(xr, base, unit, font_sb, BLACK, RIGHT);
}

// ------------------------------------------------------------------ status bar
void drawStatusBar(Canvas& c, ScreenId s, const UiContext& u, const char* title) {
    const NavState& n = *u.nav;
    // drawn black on white, then inverted: a black bar like the menu title
    c.fillRect(0, 0, W, 40, WHITE);
    c.text(10, 30, title ? title : screenName(s), font_sb, BLACK);
    // right side: alert, REC, GPS, battery
    int x = W - 10;
    // battery
    int bp = u.sys ? u.sys->battPct : -1;
    c.roundRect(x - 52, 10, 46, 22, 5, BLACK, 2);
    c.fillRoundRect(x - 6, 15, 5, 12, 2, BLACK);
    if (bp >= 0) c.fillRoundRect(x - 48, 14, std::max(0, std::min(38, bp * 38 / 100)), 14, 3, BLACK);
    // charging: a lightning bolt across the battery, with a gap around it so it shows on both the
    // empty and the filled part
    bool chg = u.sys && (u.sys->charging || u.sys->chgStat == 1 || u.sys->chgStat == 2);
    if (chg) {
        int bx = x - 29, by = 21;
        Pt bolt[6] = {{bx + 4, by - 11}, {bx - 7, by + 2}, {bx - 1, by + 2}, {bx - 4, by + 11}, {bx + 7, by - 2}, {bx + 1, by - 2}};
        c.polyline(bolt, 6, WHITE, 5, true);  // gap around the bolt (cuts through the level bar)
        c.fillPolygon(bolt, 6, BLACK);
        c.polyline(bolt, 6, BLACK, 1, true);
    }
    char b[24];
    std::snprintf(b, sizeof b, bp >= 0 ? "%d%%" : "?", bp);
    x -= 60;
    x -= c.text(x, 30, b, font_sb, BLACK, RIGHT) + 4;
    x -= 16;
    // GPS
    if (n.fix) std::snprintf(b, sizeof b, "GPS %d", n.sats);
    else std::snprintf(b, sizeof b, "GPS –");
    int gw = c.text(x, 30, b, font_sb, BLACK, RIGHT);
    if (!n.fix) c.invertRoundRect(x - gw - 6, 4, gw + 12, 32, 8);
    x -= gw + 20;
    if (u.sys && u.sys->recording) {
        int rw = c.text(x, 30, "REC", font_sb, BLACK, RIGHT);
        c.fillCircle(x - rw - 12, 20, 7, BLACK);
        x -= rw + 34;
    }
    if (u.sys && u.sys->phoneState >= 2) {
        // phone connected (Android app)
        int w = Canvas::textWidth("TEL", font_sb) + 10;
        c.roundRect(x - w, 4, w, 32, 8, BLACK, 2);
        c.text(x - w / 2, 30, "TEL", font_sb, BLACK, CENTER);
        x -= w + 8;
    }
    if (u.traffic) {
        // FANET: number of aircraft heard in the last minute; inverted on a caution/alarm
        int cnt = 0, lvl = 0;
        for (const auto& t : *u.traffic)
            if (t.lastMs && t.ageS <= 60 && !t.ground) {
                cnt++;
                lvl = std::max(lvl, t.level);
            }
        if (cnt > 0) {
            std::snprintf(b, sizeof b, "FN %d", cnt);
            int w = Canvas::textWidth(b, font_sb) + 10;
            if (lvl >= 2) c.fillRoundRect(x - w, 4, w, 32, 8, BLACK);
            else c.roundRect(x - w, 4, w, 32, 8, BLACK, 2);
            c.text(x - w / 2, 30, b, font_sb, lvl >= 2 ? WHITE : BLACK, CENTER);
            x -= w + 8;
        }
    }
    if (u.sys && u.sys->bfState == 3) {
        // BlueFly connected; inverted when it is the active altitude source
        bool act = n.altSource == nav::AltSource::BlueFly;
        int w = Canvas::textWidth("BF", font_sb) + 10;
        if (act) c.fillRoundRect(x - w, 4, w, 32, 8, BLACK);
        else c.roundRect(x - w, 4, w, 32, 8, BLACK, 2);
        c.text(x - w / 2, 30, "BF", font_sb, act ? WHITE : BLACK, CENTER);
        x -= w + 8;
    }
    if (u.sys && u.sys->backlight) {
        // front light ON: inverted box with a sun icon - easy to spot that it drains the battery
        int bx = x - 34;
        c.fillRoundRect(bx, 4, 34, 32, 8, BLACK);
        int cx = bx + 17, cy = 20;
        c.fillCircle(cx, cy, 5, WHITE);
        for (int k = 0; k < 8; k++) {
            float a = k * 3.14159265f / 4;
            c.line(cx + (int)std::lround(std::cos(a) * 8), cy + (int)std::lround(std::sin(a) * 8),
                   cx + (int)std::lround(std::cos(a) * 12), cy + (int)std::lround(std::sin(a) * 12), WHITE, 2);
        }
        x -= 34 + 8;
    }
    if (u.alerts) {
        int a = u.alerts->topAny();
        if (a >= 0) {
            c.fillRoundRect(x - 30, 4, 30, 32, 8, BLACK);
            c.text(x - 15, 30, "!", font_sb, WHITE, CENTER);
            x -= 30 + 8;
        }
    }
    // centre: clock + flight time, placed after the right-hand icons are known (x = their left edge)
    int titleEnd = 10 + Canvas::textWidth(title ? title : screenName(s), font_sb);
    std::string clk = n.timeValid ? fmtClock(localSec(u)) : "--:--";
    std::string ft = n.phase == nav::Phase::Flying ? "▲ " + fmtDur((float)n.flightTimeS) : "";
    int cw = Canvas::textWidth(clk.c_str(), font_sb), fw = ft.empty() ? 0 : Canvas::textWidth(ft.c_str(), font_sb) + 12;
    int cx = std::min(305, x - 12 - cw - fw);
    bool dots = !title && cx >= 190 + SCR_COUNT * 12 + 4;  // page dots only when there is room
    if (dots) {
        for (int i = 0; i < SCR_COUNT; i++) {
            int dx = 190 + i * 12;
            if (i == s) c.fillCircle(dx, 20, 5, BLACK);
            else c.circle(dx, 20, 5, BLACK, 1);
        }
    }
    if (cx < titleEnd + 12) {  // very crowded: keep the flight time, drop the clock
        cw = -12;
        cx = std::max(titleEnd + 12, x - 12 - fw);
    } else {
        c.text(cx, 30, clk, font_sb, BLACK);
    }
    if (!ft.empty()) c.text(cx + cw + 12, 30, ft, font_sb, BLACK);
    c.invertRect(0, 0, W, 40);
}

// ------------------------------------------------------------------ FLIGHT
static void varioBar(Canvas& c, int x, int y, int w, int h, float v, float range) {
    // rounded track, ticks every 1 m/s (longer every 2), a bold zero line; climb solid, sink hatched
    c.roundRect(x, y, w, h, w / 2, BLACK, 2);
    int mid = y + h / 2;
    int half = h / 2 - w / 2;  // usable half height (the round ends are not part of the scale)
    for (int k = -5; k <= 5; k++) {
        int yy = mid - k * half / 5;
        if (k) c.fillRect(x + w + 4, yy - 1, k % 2 ? 7 : 12, 2, BLACK);
    }
    float vv = std::max(-range, std::min(range, v));
    int len = (int)std::lround(vv / range * half);
    int iw = w - 10, ir = iw / 2;
    // rounded at the far end, square at the zero line: draw a longer pill, wipe the part past zero
    if (len > 0) {
        c.fillRoundRect(x + 5, mid - len, iw, len + ir, ir, BLACK);
        c.fillRect(x + 5, mid + 1, iw, ir, WHITE);
    } else if (len < 0) {
        c.fillRoundRect(x + 5, mid - ir, iw, -len + ir, ir, BLACK, HATCH);
        c.fillRect(x + 5, mid - ir, iw, ir, WHITE);
    }
    c.fillRect(x - 3, mid - 1, w + 22, 3, BLACK);
}

static void drawFlight(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    // cards
    card(c, 4, 44, 267, 377);      // vario
    card(c, 273, 44, 627, 187);    // altitude
    card(c, 273, 193, 447, 282);   // above takeoff
    card(c, 453, 193, 627, 282);   // AGL
    card(c, 273, 288, 447, 377);   // ground speed
    card(c, 453, 288, 627, 377);   // track
    card(c, 633, 44, 955, 227);    // home
    card(c, 633, 233, 955, 377);   // wind
    card(c, 4, 383, 477, 535);     // fuel
    card(c, 483, 383, 955, 535);   // glide

    // vario column
    varioBar(c, 14, 58, 32, 308, n.vario1s, 5.f);
    label(c, 80, 70, n.altSource == nav::AltSource::Gps       ? "VARIO (GPS)"
                     : n.altSource == nav::AltSource::BlueFly ? "VARIO  BlueFly"
                                                              : "VARIO  m/s");
    c.text(256, 190, fmtSigned1(n.vario1s), std::fabs(n.vario1s) >= 9.95f ? font_l : font_xl, BLACK, RIGHT);
    label(c, 80, 262, TR("średnio 30 s", "30 s average"));
    c.text(256, 330, fmtSigned1(n.varioAvg), font_l, BLACK, RIGHT);

    // altitude column
    label(c, 284, 68, (std::string(TR("WYSOKOŚĆ MSL", "ALTITUDE MSL")) + srcSuffix(n.altSource)).c_str());
    valueUnit(c, 616, 170, fmtInt(n.altMsl), font_xl, "m");
    label(c, 284, 214, TR("OD STARTU", "ABOVE T/O"));
    valueUnit(c, 437, 270, fmtInt(n.aglTakeoff), font_l, "m");
    label(c, 464, 214, "AGL");
    valueUnit(c, 616, 270, fmtInt(n.aglTerrain), font_l, "m");
    label(c, 284, 310, TR("PRĘDKOŚĆ GS", "GND SPEED"));
    valueUnit(c, 437, 366, n.fix ? fmtInt(n.gsKmh) : "––", font_l, "km/h");
    label(c, 464, 310, TR("KURS", "TRACK"));
    c.text(616, 366, n.fix ? fmtDeg(n.trackDeg) : "––", font_l, BLACK, RIGHT);

    // home
    label(c, 644, 68, TR("START", "HOME"));
    if (n.homeSet && n.fix) {
        valueUnit(c, 830, 130, fmtDistKm(n.homeDistM), font_l, "km");
        float rel = (float)nav::wrap180(n.homeBrg - n.trackDeg);
        c.circle(895, 120, 52, BLACK, 2);
        c.arrow(895, 120, 90, rel, BLACK);
        std::string ete = TR("czas ", "ETE ") + fmtDur(n.homeEteS) + "   " + fmtDeg(n.homeBrg);
        c.text(642, 210, ete, font_sb, BLACK);
    } else {
        c.text(642, 130, TR("brak", "none"), font_m, BLACK);
    }

    // wind
    label(c, 644, 256, TR("WIATR", "WIND"));
    if (n.wind.valid) {
        valueUnit(c, 830, 320, fmtInt(n.wind.speedKmh), font_l, "km/h");
        // arrow shows where the wind blows TO, relative to track (up = our track)
        float rel = (float)nav::wrap180(n.wind.fromDeg + 180.f - n.trackDeg);
        c.circle(895, 310, 52, BLACK, 2);
        c.arrow(895, 310, 86, rel, BLACK, true);
        std::string fr = TR("z ", "from ") + fmtDeg(n.wind.fromDeg);
        if (n.wind.ageS > 300) fr += "  (" + std::to_string(n.wind.ageS / 60) + " min)";
        c.text(642, 368, fr, font_sb, BLACK);
    } else {
        c.text(642, 312, TR("brak danych", "no data"), font_m, BLACK);
        c.text(642, 360, TR("wykonaj zakręt 360°", "fly a 360° turn"), font_s, BLACK);
    }

    // fuel
    label(c, 16, 406, n.engineOn ? TR("PALIWO – ZAPAS CZASU", "FUEL – ENDURANCE") : TR("PALIWO – SILNIK WYŁ.", "FUEL – ENGINE OFF"));
    valueUnit(c, 250, 470, fmtDur(n.enduranceMin * 60.f), font_l, "h");
    char b[64];
    std::snprintf(b, sizeof b, "%.1f l", (double)n.fuelLeftL);
    c.text(470, 470, b, font_m, BLACK, RIGHT);
    if (n.homeSet) {
        if (n.returnMarginMin < 0) {
            pill(c, 12, 486, 469, 527, TR("WRACAJ – brak paliwa na powrót", "TURN BACK – not enough fuel"));
        } else {
            std::snprintf(b, sizeof b, TR("powrót: OK  zapas +%s", "return: OK  margin +%s"), fmtDur(n.returnMarginMin * 60.f).c_str());
            c.text(16, 520, b, font_sb, BLACK);
        }
    }

    // glide
    label(c, 494, 406, TR("DOSKONAŁOŚĆ L/D", "GLIDE RATIO L/D"));
    int ldw;
    if (!std::isnan(n.ldCurrent)) {
        std::snprintf(b, sizeof b, "%.1f", (double)n.ldCurrent);
        ldw = c.text(492, 470, b, font_l, BLACK);
    } else {
        ldw = c.text(492, 470, "––", font_l, BLACK);
    }
    std::snprintf(b, sizeof b, TR("biegun. %.1f", "polar %.1f"), (double)u.set->glideRatio);
    c.text(492 + ldw + 12, 470, b, font_s, BLACK);
    label(c, 944, 432, TR("dolot do startu", "arrival at home"), RIGHT);
    if (n.homeSet && !std::isnan(n.homeArrivalAgl)) {
        std::snprintf(b, sizeof b, "%+d m", (int)std::lround(n.homeArrivalAgl - u.set->glideMarginM));
        c.text(944, 474, b, font_m, BLACK, RIGHT);
    }
    if (n.homeSet) {
        if (n.homeReachable) {
            c.text(719, 520, TR("✓ DOLECISZ DO STARTU BEZ SILNIKA", "✓ HOME WITHIN GLIDE, ENGINE OFF"), font_s, BLACK, CENTER);
        } else {
            pill(c, 491, 486, 947, 527, TR("START POZA ZASIĘGIEM ŚLIZGU", "HOME OUT OF GLIDE RANGE"));
        }
    }
}

// ------------------------------------------------------------------ FANET traffic (shared)
// entries worth showing: have a position, heard within the last 60 s
static std::vector<const nav::Traffic*> shownTraffic(const UiContext& u, size_t maxN = 40) {
    std::vector<const nav::Traffic*> v;
    if (!u.traffic) return v;
    for (const auto& t : *u.traffic) {
        if (!t.lastMs || t.ageS > 60) continue;
        v.push_back(&t);
        if (v.size() >= maxN) break;
    }
    return v;
}

static std::string trafficName(const nav::Traffic& t) {
    return t.name.empty() ? "ID " + nav::fanetAddrStr(t.addr) : t.name;
}

static std::string fmtDz(float dz) {
    char b[16];
    dz = std::max(-9999.f, std::min(9999.f, dz));
    std::snprintf(b, sizeof b, "%+d", (int)std::lround(dz));
    return b;
}

// Other aircraft on a map. to(): lat/lon -> screen, rotDeg: map rotation (track-up), clip: map area.
template <class ToScreen>
static void drawTrafficOnMap(Canvas& c, const UiContext& u, ToScreen to, float rotDeg, int x0, int y0, int x1,
                             int y1) {
    auto list = shownTraffic(u);
    std::vector<DebugBox> used;  // label boxes (labels that would overlap are left out)
    // draw the most important last (on top)
    for (auto it = list.rbegin(); it != list.rend(); ++it) {
        const nav::Traffic& t = **it;
        Pt p = to(t.lat, t.lon);
        if (p.x < x0 - 10 || p.x > x1 + 10 || p.y < y0 - 10 || p.y > y1 + 10) continue;
        if (t.ground) {
            c.fillCircle(p.x, p.y, 10, WHITE);
            c.circle(p.x, p.y, 8, BLACK, 2);
            c.fillRect(p.x - 2, p.y - 2, 5, 5, BLACK);
            continue;
        }
        c.fillCircle(p.x, p.y, 19, WHITE);
        c.arrow(p.x, p.y, 32, t.headingDeg - rotDeg, BLACK, t.stale());
        if (t.level >= 2) c.circle(p.x, p.y, 26, BLACK, t.level >= 3 ? 5 : 3);
        // height difference (+ above us) and climb arrow; name when close or threatening
        std::string l = fmtDz(t.dzM) + (t.climbMs > 0.5f ? "↑" : t.climbMs < -0.5f ? "↓" : "");
        bool named = t.level >= 2 || t.distM < 2000;
        std::string nm = named ? trafficName(t).substr(0, 10) : "";
        int lw = std::max(Canvas::textWidth(l.c_str(), font_s), nm.empty() ? 0 : Canvas::textWidth(nm.c_str(), font_s));
        int lx = p.x + 24 + lw > x1 ? p.x - 24 - lw : p.x + 24;
        int ly1 = p.y + (nm.empty() ? 4 : 28);
        bool clash = false;
        for (auto& b : used)
            if (!(lx + lw < b.x0 || lx > b.x1 || ly1 < b.y0 || p.y - 20 > b.y1)) clash = true;
        if (clash && t.level < 2) continue;
        used.push_back({lx, p.y - 20, lx + lw, ly1, ""});
        c.fillRect(lx - 2, p.y - 20, lw + 4, nm.empty() ? 24 : 48, WHITE);
        c.text(lx, p.y, l, font_s, BLACK);
        if (!nm.empty()) c.text(lx, p.y + 24, nm, font_s, BLACK);
    }
}

// RUCH screen: list on the left, radar (track up) on the right
static const int kTrRowY = 92, kTrRowH = 58, kTrRows = 7, kTrListW = 580;

int trafficRowAt(const UiContext& u, int x, int y) {
    if (x < 120 || x >= kTrListW || y < kTrRowY) return -1;
    int r = (y - kTrRowY) / kTrRowH;
    auto list = shownTraffic(u, kTrRows);
    if (r < 0 || r >= (int)list.size()) return -1;
    // index into u.traffic
    return (int)(list[r] - u.traffic->data());
}

static void drawTraffic(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    const SysInfo* s = u.sys;
    auto list = shownTraffic(u);
    float trk = n.fix ? n.trackDeg : 0.f;
    // ---- list
    card(c, 4, 44, kTrListW - 3, 505);
    card(c, kTrListW + 3, 44, W - 5, H - 5);
    label(c, 16, 74, "PILOT");
    label(c, 300, 74, TR("ODL.", "DIST"), RIGHT);
    label(c, 345, 74, TR("KIER.", "BRG"), CENTER);
    label(c, 476, 74, TR("WYS.", "ALT"), RIGHT);
    label(c, 564, 74, "m/s", RIGHT);
    c.hline(6, kTrRowY - 4, kTrListW - 14, BLACK);
    if (list.empty()) {
        c.text(20, 160, TR("Brak innych pilotów", "No other pilots"), font_m, BLACK);
        c.text(20, 196, TR("w zasięgu FANET", "in FANET range"), font_m, BLACK);
        c.text(20, 250, TR("Widać tylko urządzenia FANET", "Only FANET devices are shown"), font_s, BLACK);
        c.text(20, 278, "(Skytraxx, XC Tracer, Naviter, Burnair…).", font_s, BLACK);
        c.text(20, 306, TR("Samoloty i szybowce z samym FLARM", "Aircraft and gliders with FLARM only"), font_s, BLACK);
        c.text(20, 334, TR("nie są widoczne.", "are not visible."), font_s, BLACK);
    }
    for (int i = 0; i < (int)list.size() && i < kTrRows; i++) {
        const nav::Traffic& t = *list[i];
        int y = kTrRowY + i * kTrRowH;
        bool inv = t.level >= 2;
        uint8_t fg = inv ? WHITE : BLACK;
        if (inv) c.fillRoundRect(8, y, kTrListW - 18, kTrRowH - 4, 10, BLACK);
        c.text(16, y + 27, trunc(trafficName(t), font_sb, 200), font_sb, fg);
        const char* types[] = {TR("inny", "other"), TR("paralotnia", "paraglider"), TR("lotnia", "hang glider"), TR("balon", "balloon"), TR("szybowiec", "glider"), TR("samolot", "aircraft"), TR("śmigłowiec", "helicopter"), TR("dron", "drone")};
        char b[48];
        if (t.ground) std::snprintf(b, sizeof b, "%s", TR("na ziemi", "on ground"));
        else std::snprintf(b, sizeof b, "%s", types[t.aircraft & 7]);
        std::string sub = b;
        if (t.ageS >= 10) sub += "  " + std::to_string((int)t.ageS) + " s";
        c.text(16, y + 51, trunc(sub, font_s, 200), font_s, fg);
        c.text(300, y + 40, fmtDistKm(t.distM), font_m, fg, RIGHT);
        // direction relative to our track (up = ahead)
        if (inv) c.fillCircle(345, y + 28, 22, WHITE);
        c.arrow(345, y + 28, 40, (float)nav::wrap180(t.brgDeg - trk), BLACK);
        if (!t.ground) {
            c.text(476, y + 40, fmtDz(t.dzM), font_m, fg, RIGHT);
            c.text(564, y + 40, fmtSigned1(t.climbMs), font_s, fg, RIGHT);
        }
        if (i + 1 < kTrRows) c.hline(16, y + kTrRowH - 2, kTrListW - 34, BLACK);
    }
    // status line
    {
        std::string st;
        if (!s || s->fanetState == 0) st = TR("FANET wyłączony (Menu > FANET)", "FANET off (Menu > FANET)");
        else if (s->fanetState == 3) st = "FANET: " + (s->fanetErr.empty() ? std::string(TR("błąd radia", "radio error")) : s->fanetErr);
        else {
            st = s->fanetState == 2 ? TR("nadaję", "transmitting") : TR("tylko odbiór", "receive only");
            st += "  ·  ID " + s->fanetId + "  ·  online " + std::string(s->fanetOnline ? TR("TAK", "YES") : TR("NIE", "NO"));
        }
        c.text(12, 530, trunc(st, font_s, kTrListW - 20), font_s, BLACK);
    }
    // ---- radar
    const int cx = (kTrListW + W) / 2, cy = 296, R = 178;
    static const float ranges[] = {1000, 2000, 5000, 10000, 20000};
    float far = 0;
    for (size_t i = 0; i < list.size() && i < 5; i++) far = std::max(far, list[i]->distM);
    float range = ranges[4];
    for (float r : ranges)
        if (far <= r * 0.95f) { range = r; break; }
    c.circle(cx, cy, R, BLACK, 2);
    c.circle(cx, cy, R / 2, BLACK, 1, 6);
    char rb[24];
    std::snprintf(rb, sizeof rb, "%g km", (double)range / 1000);
    c.text(W - 16, 72, rb, font_sb, BLACK, RIGHT);
    c.text(W - 16, 526, TR("KURS↑", "TRK↑"), font_s, BLACK, RIGHT);
    // own aircraft: triangle pointing up
    Pt me[3] = {{cx, cy - 16}, {cx - 11, cy + 12}, {cx + 11, cy + 12}};
    c.fillPolygon(me, 3, BLACK);
    std::vector<DebugBox> used;  // label boxes already drawn (skip overlapping labels)
    auto freeBox = [&](int x0, int y0, int x1, int y1) {
        for (auto& b : used)
            if (!(x1 < b.x0 || x0 > b.x1 || y1 < b.y0 || y0 > b.y1)) return false;
        used.push_back({x0, y0, x1, y1, ""});
        return true;
    };
    for (auto it = list.begin(); it != list.end(); ++it) {  // most important first: it keeps its label
        const nav::Traffic& t = **it;
        float d = std::min(t.distM / range, 1.0f) * R;
        float a = (float)((t.brgDeg - trk) * nav::kDeg2Rad);
        int x = cx + (int)std::lround(std::sin(a) * d), y = cy - (int)std::lround(std::cos(a) * d);
        if (t.ground) {
            c.circle(x, y, 7, BLACK, 2);
            continue;
        }
        c.fillCircle(x, y, 15, WHITE);
        c.arrow(x, y, 26, t.headingDeg - trk, BLACK, t.stale());
        if (t.level >= 2) c.circle(x, y, 21, BLACK, t.level >= 3 ? 5 : 3);
        std::string l = fmtDz(t.dzM);
        int tw = Canvas::textWidth(l.c_str(), font_s);
        int lx = x + 18 + tw > W - 12 ? x - 18 - tw : x + 18;
        if (!freeBox(lx - 2, y - 2, lx + tw + 2, y + 22)) continue;
        c.fillRect(lx - 2, y - 2, tw + 4, 24, WHITE);
        c.text(lx, y + 18, l, font_s, BLACK);
    }
}

// Over other screens: the most threatening aircraft at "caution" level (alarm level uses the
// full-width alert banner). Black frame, top right, under the status bar.
void drawTrafficHint(Canvas& c, const UiContext& u) {
    auto list = shownTraffic(u, 1);
    if (list.empty() || list[0]->level < 2) return;
    const nav::Traffic& t = *list[0];
    const NavState& n = *u.nav;
    PenScope red(COL_RED);
    const int x = W - 330, y = 44, w = 326, h = 118;
    c.fillRoundRect(x, y, w, h, kCardR + 4, BLACK);
    c.fillRoundRect(x + 5, y + 5, w - 10, h - 10, kCardR, WHITE);
    float rel = (float)nav::wrap180(t.brgDeg - (n.fix ? n.trackDeg : 0.f));
    c.circle(x + 56, y + 59, 44, BLACK, 2);
    c.arrow(x + 56, y + 59, 72, rel, BLACK);
    char b[48];
    std::snprintf(b, sizeof b, TR("RUCH  godz. %d", "TFC  %d o'clock"), nav::clockPosition(rel));
    c.text(x + 110, y + 34, b, font_sb, BLACK);
    std::string d;
    if (t.distM < 1000) d = std::to_string((int)std::lround(t.distM)) + " m  " + fmtDz(t.dzM) + " m";
    else d = fmtDistKm(t.distM) + " km  " + fmtDz(t.dzM) + " m";
    c.text(x + 110, y + 72, d, font_sb, BLACK);
    c.text(x + 110, y + 104, trunc(trafficName(t), font_s, w - 120), font_s, BLACK);
}

// Active route on a map: thin line + numbered markers (square = landing field). The point being
// flown to is black with a white number and its name.
template <class ToScreen>
static void drawRouteOnMap(Canvas& c, const UiContext& u, ToScreen to, int x0, int y0, int x1, int y1) {
    if (!u.route || u.route->pts.empty()) return;
    const auto& pts = u.route->pts;
    static std::vector<Pt> p;  // reused between frames: no heap churn on every redraw
    p.clear();
    p.reserve(pts.size());
    for (const auto& w : pts) p.push_back(to(w.lat, w.lon));
    if (p.size() > 1) c.polyline(p.data(), (int)p.size(), BLACK, 2);
    int act = (u.nav && u.nav->tgtKind == nav::TargetKind::Route) ? u.route->active : -1;
    for (size_t i = 0; i < p.size(); i++) {
        if (p[i].x < x0 - 20 || p[i].x > x1 + 20 || p[i].y < y0 - 20 || p[i].y > y1 + 20) continue;
        bool a = (int)i == act;
        char num[12];
        std::snprintf(num, sizeof num, "%d", (int)i + 1);
        if (pts[i].isLanding()) {
            c.fillRect(p[i].x - 14, p[i].y - 14, 28, 28, a ? BLACK : WHITE);
            c.rect(p[i].x - 14, p[i].y - 14, 28, 28, BLACK, 2);
        } else {
            c.fillCircle(p[i].x, p[i].y, 15, a ? BLACK : WHITE);
            c.circle(p[i].x, p[i].y, 15, BLACK, 2);
        }
        c.text(p[i].x, p[i].y + 8, num, font_s, a ? WHITE : BLACK, CENTER);
        if (a) {
            std::string nm = pts[i].name.substr(0, 14);
            int tw = Canvas::textWidth(nm.c_str(), font_s);
            int lx = p[i].x + 20 + tw > x1 ? p[i].x - 20 - tw : p[i].x + 20;
            c.fillRect(lx - 2, p[i].y - 30, tw + 4, 24, WHITE);
            c.text(lx, p[i].y - 10, nm, font_s, BLACK);
        }
    }
}

// ------------------------------------------------------------------ MAP
struct MapView {
    nav::LocalProj pr;
    float mpp;      // metres per pixel
    float rotDeg;   // track-up rotation
    int cx, cy;
    Pt toScreen(double lat, double lon) const {
        float x, y;
        pr.toXY(lat, lon, x, y);
        float a = rotDeg * (float)nav::kDeg2Rad, s = std::sin(a), c = std::cos(a);
        float r = x * c - y * s, f = x * s + y * c;
        return {cx + (int)std::lround(r / mpp), cy - (int)std::lround(f / mpp)};
    }
};

static const float kMapRangesKm[] = {1, 2, 5, 10, 20, 50};
static const int kMapRangeCount = 6;

static bool isStrongClass(const nav::Airspace& a) {
    return a.cls == "P" || a.cls == "R" || a.cls == "Q" || a.cls == "CTR" || a.type == "TRA" || a.type == "CTR" ||
           a.name.find("CTR") != std::string::npos;
}

static Pattern mapPattern(const nav::Airspace& a) {
    std::string n = a.name;
    if (a.cls == "P" || a.cls == "R" || a.cls == "Q" || n.rfind("EPP", 0) == 0 || n.rfind("EPR", 0) == 0 ||
        n.rfind("EPD", 0) == 0)
        return MAP_DENSE;
    if (isStrongClass(a) || a.type == "TRA" || a.type == "TSA" || n.rfind("EPTR", 0) == 0 || n.rfind("EPTS", 0) == 0)
        return MAP_MEDIUM;
    return MAP_LIGHT;
}

static void drawHome(Canvas& c, Pt p) {
    Pt roof[3] = {{p.x - 14, p.y - 2}, {p.x, p.y - 16}, {p.x + 14, p.y - 2}};
    c.fillPolygon(roof, 3, BLACK);
    c.fillRect(p.x - 10, p.y - 2, 20, 14, BLACK);
    c.fillRect(p.x - 3, p.y + 4, 6, 8, WHITE);
}

static void drawMap(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    const int MW = 680, MY = 40, MH = 500;
    int idx = std::max(0, std::min(kMapRangeCount - 1, u.set->mapScaleIdx));
    float rangeKm = kMapRangesKm[idx];
    MapView v;
    v.cx = MW / 2;
    v.cy = u.set->mapNorthUp ? MY + MH / 2 : MY + 330;
    v.mpp = rangeKm * 1000.f / (v.cy - MY);
    v.rotDeg = u.set->mapNorthUp ? 0.f : n.trackDeg;
    double lat = n.fix ? n.lat : n.homeLat, lon = n.fix ? n.lon : n.homeLon;
    if (!n.fix && !n.homeSet) {
        c.text(MW / 2, 290, TR("Czekam na GPS…", "Waiting for GPS…"), font_m, BLACK, CENTER);
    } else {
        v.pr.init(lat, lon);
        float viewR = std::hypot((float)MW, (float)MH) * v.mpp;
        // airspaces: pass 1 = hatched interiors (behind everything), pass 2 = outlines + labels
        if (u.asp) {
            const auto& zs = u.asp->zones();
            float dLat = viewR / 111000.f, dLon = dLat / std::max(0.2f, (float)std::cos(lat * nav::kDeg2Rad));
            static std::vector<Pt> pts;  // reused between frames
            for (size_t i = 0; i < zs.size(); i++) {
                const auto& a = zs[i];
                if (lat < a.minLat - dLat || lat > a.maxLat + dLat || lon < a.minLon - dLon || lon > a.maxLon + dLon) continue;
                if (u.set->isIgnoredClass(a.cls)) continue;
                if (u.asp->activationNow(a, n.utcSec, n.dateYmd) == nav::Activation::Inactive) continue;
                // hatch only zones that matter at the current height (inside or within 2x vertical buffer);
                // zones far above/below are drawn as outline only
                if (!std::isnan(n.altMsl)) {
                    float band = std::max(150.f, 2 * u.set->asVertWarnM);
                    float fl = a.lower.toMsl(n.groundMsl, u.set->qnhHpa), cl = a.upper.toMsl(n.groundMsl, u.set->qnhHpa);
                    if (n.altMsl < fl - band || n.altMsl > cl + band) continue;
                }
                pts.clear();
                for (size_t k = 0; k < a.lat.size(); k++) pts.push_back(v.toScreen(a.lat[k], a.lon[k]));
                PenScope red(COL_RED);
                c.fillPolygon(pts.data(), (int)pts.size(), BLACK, mapPattern(a));
            }
        }
        if (u.asp) {
            const auto& zs = u.asp->zones();
            float dLat = viewR / 111000.f, dLon = dLat / std::max(0.2f, (float)std::cos(lat * nav::kDeg2Rad));
            static std::vector<Pt> pts;  // reused between frames
            for (size_t i = 0; i < zs.size(); i++) {
                const auto& a = zs[i];
                if (lat < a.minLat - dLat || lat > a.maxLat + dLat || lon < a.minLon - dLon || lon > a.maxLon + dLon) continue;
                if (u.set->isIgnoredClass(a.cls)) continue;
                pts.clear();
                for (size_t k = 0; k < a.lat.size(); k++) pts.push_back(v.toScreen(a.lat[k], a.lon[k]));
                nav::Activation act = u.asp->activationNow(a, n.utcSec, n.dateYmd);
                bool inactive = act == nav::Activation::Inactive;
                int t = inactive ? 1 : (isStrongClass(a) ? 4 : 2);
                PenScope red(inactive ? COL_NONE : COL_RED);
                c.polyline(pts.data(), (int)pts.size(), BLACK, t, true, inactive ? 6 : 0);
                // label at the vertex closest to view centre (inside the view)
                int best = -1;
                long bd = 0x7FFFFFFFL;  // was 1L << 40: overflows the 32-bit long on ESP32 (labels never drawn)
                for (size_t k = 0; k < pts.size(); k++) {
                    if (pts[k].x < 20 || pts[k].x > MW - 140 || pts[k].y < MY + 20 || pts[k].y > MY + MH - 10) continue;
                    long dx = pts[k].x - v.cx, dy = pts[k].y - v.cy, d = dx * dx + dy * dy;
                    if (d < 90L * 90L) continue;  // keep the label off our own position
                    if (d < bd) { bd = d; best = (int)k; }
                }
                if (best >= 0) {
                    std::string lbl = a.name.substr(0, 14) + " " + a.lower.label();
                    int tw = Canvas::textWidth(lbl.c_str(), font_s);
                    c.fillRect(pts[best].x + 4, pts[best].y - 18, tw + 4, 22, WHITE);
                    c.text(pts[best].x + 6, pts[best].y, lbl, font_s, BLACK);
                }
            }
        }
        // waypoints
        if (u.wpts) {
            int shown = 0;
            for (const auto& w : u.wpts->all()) {
                Pt p = v.toScreen(w.lat, w.lon);
                if (p.x < 0 || p.x > MW || p.y < MY || p.y > MY + MH) continue;
                if (w.isLanding()) { c.rect(p.x - 7, p.y - 7, 14, 14, BLACK, 2); }
                else c.circle(p.x, p.y, 6, BLACK, 2);
                c.text(p.x + 10, p.y + 6, w.name.substr(0, 12), font_s, BLACK);
                if (++shown > 40) break;
            }
        }
        drawRouteOnMap(c, u, [&](double la, double lo) { return v.toScreen(la, lo); }, 0, MY, MW, MY + MH);
        // track
        if (u.fc) {
            const auto& tr = u.fc->track();
            static std::vector<Pt> tp;  // reused between frames (the track grows every 2 s)
            tp.clear();
            tp.reserve(tr.size() + 1);
            for (auto& p : tr) tp.push_back(v.toScreen(p.lat, p.lon));
            if (n.fix) tp.push_back({v.cx, v.cy});
            c.polyline(tp.data(), (int)tp.size(), BLACK, 2);
        }
        // glide ring
        if (u.fc && n.fix && n.phase == nav::Phase::Flying) {
            Pt ring[36];
            for (int i = 0; i < 36; i++) {
                float dir = i * 10.f;
                float r = u.fc->glideRangeM(dir);
                nav::LatLon p = nav::destination({n.lat, n.lon}, dir, r);
                ring[i] = v.toScreen(p.lat, p.lon);
            }
            c.polyline(ring, 36, BLACK, 1, true, 4);
        }
        // home + target line
        if (n.homeSet) drawHome(c, v.toScreen(n.homeLat, n.homeLon));
        if (n.tgtValid && n.fix) {
            Pt t = v.toScreen(n.tgtLat, n.tgtLon);
            c.line(v.cx, v.cy, t.x, t.y, BLACK, 2, 10);
            if (n.tgtKind != nav::TargetKind::Home) c.fillCircle(t.x, t.y, 6, BLACK);
        }
        drawTrafficOnMap(c, u, [&](double la, double lo) { return v.toScreen(la, lo); }, v.rotDeg, 0, MY, MW, MY + MH);
        // own position
        if (n.fix) {
            float a = u.set->mapNorthUp ? n.trackDeg : 0.f;
            c.fillCircle(v.cx, v.cy, 20, WHITE);
            c.arrow(v.cx, v.cy, 40, a, BLACK);
        }
    }
    // frame decorations: north arrow, wind, scale
    {
        // north indicator: circle with "N" and a pointer on the rim
        const int nx = 44, ny = MY + 50, nr = 28;
        c.fillCircle(nx, ny, nr + 2, WHITE);
        c.circle(nx, ny, nr, BLACK, 2);
        c.text(nx, ny + 9, "N", font_sb, BLACK, CENTER);
        float r = (u.set->mapNorthUp ? 0.f : -n.trackDeg) * (float)nav::kDeg2Rad;
        float sx = std::sin(r), cy = std::cos(r);
        Pt tri[3] = {{nx + (int)(sx * (nr + 10)), ny - (int)(cy * (nr + 10))},
                     {nx + (int)(sx * (nr - 4) + cy * 9), ny - (int)(cy * (nr - 4) - sx * 9)},
                     {nx + (int)(sx * (nr - 4) - cy * 9), ny - (int)(cy * (nr - 4) + sx * 9)}};
        c.fillPolygon(tri, 3, BLACK);
    }
    if (n.wind.valid) {
        float rel = u.set->mapNorthUp ? n.wind.fromDeg + 180.f : n.wind.fromDeg + 180.f - n.trackDeg;
        c.fillRoundRect(MW - 124, MY + 8, 116, 80, kCardR, WHITE);
        c.roundRect(MW - 124, MY + 8, 116, 80, kCardR, BLACK, 2);
        c.arrow(MW - 92, MY + 48, 56, rel, BLACK, true);
        c.text(MW - 18, MY + 58, fmtInt(n.wind.speedKmh), font_m, BLACK, RIGHT);
    }
    // scale bar = range/2
    {
        float km = rangeKm / 2;
        int px = (int)(km * 1000.f / v.mpp);
        int y = MY + MH - 14;
        c.fillRect(8, y - 30, px + 70, 40, WHITE);
        c.fillRect(14, y, px, 5, BLACK);
        c.vline(14, y - 8, 13, BLACK);
        c.vline(14 + px, y - 8, 13, BLACK);
        char b[16];
        if (km < 1) std::snprintf(b, sizeof b, "%d m", (int)(km * 1000));
        else std::snprintf(b, sizeof b, km < 10 ? "%.1f km" : "%.0f km", (double)km);
        c.text(20 + px, y + 4, b, font_s, BLACK);
    }
    c.text(MW - 10, MY + MH - 10, u.set->mapNorthUp ? "N↑" : TR("KURS↑", "TRK↑"), font_s, BLACK, RIGHT);

    // side panel
    const int SX = MW + 2;
    c.fillRect(MW, MY, W - MW, MH, WHITE);
    card(c, MW + 6, 44, W - 5, 273);
    card(c, MW + 6, 279, W - 5, H - 5);
    label(c, SX + 10, MY + 28, TR("WYS. MSL", "ALT MSL"));
    valueUnit(c, W - 16, MY + 74, fmtInt(n.altMsl), font_l, "m");
    label(c, SX + 10, MY + 104, "VARIO");
    valueUnit(c, W - 16, MY + 152, fmtSigned1(n.vario1s), font_l, "m/s");
    label(c, SX + 10, MY + 182, "GS");
    valueUnit(c, W - 16, MY + 222, n.fix ? fmtInt(n.gsKmh) : "––", font_m, "km/h");
    label(c, SX + 10, MY + 262, TR("NAJBLIŻSZA STREFA", "NEAREST AIRSPACE"));
    if (u.hits && !u.hits->empty() && u.asp && u.hits->front().idx >= 0 &&
        u.hits->front().idx < (int)u.asp->zones().size()) {
        const nav::AirspaceHit& h = u.hits->front();
        const nav::Airspace& a = u.asp->zones()[h.idx];
        c.text(SX + 10, MY + 296, trunc(a.name, font_sb, W - SX - 20), font_sb, BLACK);
        std::string lim = a.cls + "  " + a.lower.label() + " – " + a.upper.label();
        c.text(SX + 10, MY + 324, trunc(lim, font_s, W - SX - 20), font_s, BLACK);
        char b[48];
        if (h.insideH && h.vpos == nav::VertPos::Inside) {
            pill(c, SX + 10, MY + 336, W - 14, MY + 386, TR("W STREFIE!", "INSIDE!"), font_m);
        } else if (h.insideH) {
            c.text(SX + 10, MY + 364, h.vpos == nav::VertPos::Below ? TR("pod strefą", "below") : TR("nad strefą", "above"), font_sb, BLACK);
            std::snprintf(b, sizeof b, "%d", (int)h.vertMarginM);
            valueUnit(c, W - 16, MY + 380, b, font_l, "m");
        } else {
            float rel = (float)nav::wrap180(h.bearingDeg - (u.set->mapNorthUp ? 0 : n.trackDeg));
            valueUnit(c, W - 70, MY + 380, fmtDistKm(h.distM), font_l, "km");
            c.arrow(W - 34, MY + 362, 44, rel, BLACK);
        }
        if (h.timeToEntryS >= 0) {
            std::snprintf(b, sizeof b, TR("wlot za %s", "entry in %s"), fmtDur(h.timeToEntryS, false).c_str());
            c.text(SX + 10, MY + 420, b, font_sb, BLACK);
        }
        c.text(SX + 10, MY + 448, activationLabel(u.asp->activationNow(a, n.utcSec, n.dateYmd)), font_s, BLACK);
    } else {
        bool none = u.asp && u.asp->zones().empty();
        c.text(SX + 10, MY + 300, none ? TR("brak danych stref", "no airspace data") : TR("brak stref", "no airspace"), font_sb, BLACK);
        c.text(SX + 10, MY + 328, none ? TR("(karta SD /airspace)", "(SD card /airspace)") : TR("w promieniu 20 km", "within 20 km"), font_s, BLACK);
    }
    char b[24];
    std::snprintf(b, sizeof b, TR("skala %g km", "scale %g km"), (double)rangeKm);
    c.text(W - 16, MY + MH - 14, b, font_s, BLACK, RIGHT);
}

// ------------------------------------------------------------------ TOPO (background map)
namespace {
constexpr int TY = 40, TH = 500;   // map area below the status bar
constexpr int BOXW = 214, BOXH = 92;  // corner data boxes

struct TopoProj {
    int z;
    double ox, oy;  // global pixel of the screen point (0, TY)
    Pt to(double lat, double lon) const {
        double px, py;
        nav::topoToPixel(lat, lon, z, px, py);
        double x = px - ox, y = py - oy + TY;
        x = std::max(-30000.0, std::min(30000.0, x));
        y = std::max(-30000.0, std::min(30000.0, y));
        return {(int)std::lround(x), (int)std::lround(y)};
    }
};
}  // namespace

int topoZoomTapAt(int x, int y) {
    if (x < 120 || x > 840 || y < TY) return 0;  // screen edges = previous / next screen
    return y < TY + TH / 2 ? +1 : -1;
}

static void blitTile(Canvas& c, const uint8_t* bits, int sx, int sy) {
    int r0 = std::max(0, TY - sy), r1 = std::min(256, TY + TH - sy);
    int b0 = std::max(0, -sx) / 8, b1 = std::min(32, (W - sx + 7) / 8);
    for (int r = r0; r < r1; r++) {
        const uint8_t* row = bits + r * 32;
        int y = sy + r;
        for (int b = b0; b < b1; b++) {
            uint8_t v = row[b];
            if (!v) continue;
            int x = sx + b * 8;
            for (int k = 0; k < 8; k++)
                if (v & (0x80 >> k)) c.px(x + k, y, BLACK);
        }
    }
}

// Tile into the rectangle [x0, x1) x [y0, y1) only
static void blitTileRect(Canvas& c, const uint8_t* bits, int sx, int sy, int x0, int y0, int x1, int y1) {
    int r0 = std::max(0, y0 - sy), r1 = std::min(256, y1 - sy);
    int b0 = std::max(0, x0 - sx) / 8, b1 = std::min(32, (x1 - sx + 7) / 8);
    for (int r = r0; r < r1; r++) {
        const uint8_t* row = bits + r * 32;
        int y = sy + r;
        for (int b = b0; b < b1; b++) {
            uint8_t v = row[b];
            if (!v) continue;
            int x = sx + b * 8;
            for (int k = 0; k < 8; k++)
                if ((v & (0x80 >> k)) && x + k >= x0 && x + k < x1) c.px(x + k, y, BLACK);
        }
    }
}

// Map tiles of zoom z for a screen rectangle (x0, y0, w, h); (ox, oy) = global pixel of (x0, y0).
// Every tile comes from the map area that covers it (white where there is no map). Returns the
// number of tiles drawn.
// any map area with tiles of zoom z
static bool anyAreaHasZoom(nav::TopoMap* topo, int z) {
    if (!topo) return false;
    for (const auto& a : topo->areas())
        if (a.hasZoom(z)) return true;
    return false;
}

// Zoom z drawn from the tiles of z + 1 at half size: a pixel is black when at least 2 of its 4
// source pixels are (thin lines survive, fills do not turn grey)
static int drawTilesRectHalf(Canvas& c, nav::TopoMap* topo, int z, double ox, double oy, int x0, int y0, int w, int h) {
    const int z1 = z + 1;
    const double ox1 = std::floor(ox) * 2, oy1 = std::floor(oy) * 2;
    int drawn = 0;
    int tx0 = (int)std::floor(ox1 / 256), ty0 = (int)std::floor(oy1 / 256);
    int tx1 = (int)std::floor((ox1 + 2 * w - 1) / 256), ty1 = (int)std::floor((oy1 + 2 * h - 1) / 256);
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            double la, lo;
            nav::topoToLatLon(tx * 256.0 + 128, ty * 256.0 + 128, z1, la, lo);
            int area = -1;
            for (int i = 0; i < (int)topo->areas().size(); i++)
                if (topo->areas()[i].hasZoom(z1) && topo->areas()[i].contains(la, lo)) { area = i; break; }
            if (area < 0) continue;
            const uint8_t* bits = nullptr;
            if (topo->tile(area, z1, tx, ty, &bits) != nav::TopoTile::Ok) continue;
            // screen position of the tile's top-left corner (half size: 128 x 128)
            int sx = x0 + (int)std::floor((tx * 256.0 - ox1) / 2), sy = y0 + (int)std::floor((ty * 256.0 - oy1) / 2);
            for (int r = 0; r < 128; r++) {
                int y = sy + r;
                if (y < y0 || y >= y0 + h) continue;
                const uint8_t* a = bits + (2 * r) * 32;
                const uint8_t* b = a + 32;
                for (int col = 0; col < 128; col++) {
                    int x = sx + col;
                    if (x < x0 || x >= x0 + w) continue;
                    int k = 2 * col, byte = k >> 3, bit = 0x80 >> (k & 7), bit2 = bit >> 1;
                    int n = ((a[byte] & bit) != 0) + ((a[byte] & bit2) != 0) + ((b[byte] & bit) != 0) + ((b[byte] & bit2) != 0);
                    if (n >= 2) c.px(x, y, BLACK);
                }
            }
            drawn++;
            nav::maybeYield(4);
        }
    return drawn;
}

static int drawTilesRect(Canvas& c, nav::TopoMap* topo, int z, double ox, double oy, int x0, int y0, int w, int h) {
    if (!topo || topo->areas().empty() || z < nav::kTopoMinZoom - 1 || z > nav::kTopoMaxZoom) return 0;
    if (!anyAreaHasZoom(topo, z)) return anyAreaHasZoom(topo, z + 1) ? drawTilesRectHalf(c, topo, z, ox, oy, x0, y0, w, h) : 0;
    int drawn = 0;
    int tx0 = (int)std::floor(ox / 256), ty0 = (int)std::floor(oy / 256);
    int tx1 = (int)std::floor((ox + w - 1) / 256), ty1 = (int)std::floor((oy + h - 1) / 256);
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            double la, lo;
            nav::topoToLatLon(tx * 256.0 + 128, ty * 256.0 + 128, z, la, lo);
            int area = topo->areaFor(la, lo);
            if (area < 0 || !topo->areas()[area].hasZoom(z)) {
                // the best area for this place may not have this zoom: any other that does
                area = -1;
                for (int i = 0; i < (int)topo->areas().size(); i++)
                    if (topo->areas()[i].hasZoom(z) && topo->areas()[i].contains(la, lo)) { area = i; break; }
                if (area < 0) continue;
            }
            const uint8_t* bits = nullptr;
            if (topo->tile(area, z, tx, ty, &bits) != nav::TopoTile::Ok) continue;
            int sx = x0 + (int)(tx * 256.0 - std::floor(ox)), sy = y0 + (int)(ty * 256.0 - std::floor(oy));
            blitTileRect(c, bits, sx, sy, x0, y0, x0 + w, y0 + h);
            drawn++;
        }
    return drawn;
}

// zoom level with tiles closest to "want" in any map area (or want itself when there are none)
static int nearestMapZoom(nav::TopoMap* topo, int want) {
    if (!topo) return want;
    for (int d = 0; d <= 4; d++)
        for (int zz : {want - d, want + d})
            for (const auto& a : topo->areas())
                if (a.hasZoom(zz)) return zz;
    return want;
}

// sparse dots = "no map data here"
static void noDataTile(Canvas& c, int sx, int sy) {
    int y0 = std::max(TY, sy), y1 = std::min(TY + TH, sy + 256);
    int x0 = std::max(0, sx), x1 = std::min(W, sx + 256);
    for (int y = y0; y < y1; y++) {
        if ((y - sy) % 16) continue;
        for (int x = x0; x < x1; x++)
            if ((x - sx) % 16 == 8 * (((y - sy) / 16) & 1)) c.px(x, y, BLACK);
    }
}

static void topoBox(Canvas& c, int x, int y) {
    // floating rounded card, kept 4 px off the screen edges
    int bx = x == 0 ? 4 : x - 4, by = y == TY ? TY + 4 : y - 4;
    c.fillRoundRect(bx, by, BOXW, BOXH, kCardR, WHITE);
    c.roundRect(bx, by, BOXW, BOXH, kCardR, BLACK, 2);
}

static void drawTopo(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    nav::TopoView dummy;
    nav::TopoView& v = u.topoView ? *u.topoView : dummy;
    // no fix: the map stays at the last known position (marked as old), airspace is not drawn
    const bool haveLast = !std::isnan(u.lastLat) && !std::isnan(u.lastLon);
    const bool stale = !n.fix;
    bool havePos = n.fix || haveLast || n.homeSet;
    double lat = n.fix ? n.lat : haveLast ? u.lastLat : n.homeLat, lon = n.fix ? n.lon : haveLast ? u.lastLon : n.homeLon;
    int area = (u.topo && havePos) ? u.topo->areaFor(lat, lon) : -1;
    int z = std::max(nav::kTopoMinZoom, std::min(nav::kTopoMaxZoom, u.set->topoZoom));
    if (area >= 0) {
        const nav::TopoArea& a = u.topo->areas()[area];
        if (!a.hasZoom(z)) {  // nearest zoom level that exists in this map
            for (int d = 1; d <= 4; d++) {
                if (a.hasZoom(z - d)) { z -= d; break; }
                if (a.hasZoom(z + d)) { z += d; break; }
            }
        }
    }
    const char* note = nullptr;
    if (!havePos) {
        c.text(W / 2, 290, TR("Czekam na GPS…", "Waiting for GPS…"), font_m, BLACK, CENTER);
        v.valid = false;
        return;
    }
    // view centre: re-centred only when the pilot leaves the middle 60 % of the screen,
    // then placed so that more map is visible ahead (along the track)
    double px, py;
    nav::topoToPixel(lat, lon, z, px, py);
    if (!v.valid || v.z != z || v.area != area || std::fabs(px - v.cx) > W * 0.3 || std::fabs(py - v.cy) > TH * 0.3) {
        v.cx = px;
        v.cy = py;
        if (n.fix && n.gsKmh > 8) {
            float a = n.trackDeg * (float)nav::kDeg2Rad;
            v.cx += std::sin(a) * W * 0.2;
            v.cy -= std::cos(a) * TH * 0.2;
        }
        v.z = z;
        v.area = area;
        v.valid = true;
    }
    TopoProj pr{z, std::floor(v.cx) - W / 2, std::floor(v.cy) - TH / 2};

    // tiles
    if (area >= 0) {
        int tx0 = (int)std::floor(pr.ox / 256), ty0 = (int)std::floor(pr.oy / 256);
        int tx1 = (int)std::floor((pr.ox + W - 1) / 256), ty1 = (int)std::floor((pr.oy + TH - 1) / 256);
        int bad = 0;
        for (int ty = ty0; ty <= ty1; ty++)
            for (int tx = tx0; tx <= tx1; tx++) {
                int sx = (int)(tx * 256.0 - pr.ox), sy = (int)(ty * 256.0 - pr.oy) + TY;
                const uint8_t* bits = nullptr;
                nav::TopoTile st = u.topo->tile(area, z, tx, ty, &bits);
                if (st == nav::TopoTile::Ok) blitTile(c, bits, sx, sy);
                else if (st == nav::TopoTile::NoData || st == nav::TopoTile::Error) {
                    noDataTile(c, sx, sy);
                    if (st == nav::TopoTile::Error) bad++;
                }
            }
        if (bad) note = TR("błąd odczytu mapy", "map read error");
    } else {
        note = (u.topo && !u.topo->areas().empty()) ? TR("brak mapy dla tej okolicy", "no map for this area") : TR("brak map (karta SD /maps)", "no maps (SD card /maps)");
    }

    // airspace outlines only (details: STREFY screen + alerts); not around an old position
    if (u.asp && !stale) {
        const auto& zs = u.asp->zones();
        double vlat0, vlon0, vlat1, vlon1;
        nav::topoToLatLon(pr.ox, pr.oy, z, vlat0, vlon0);
        nav::topoToLatLon(pr.ox + W, pr.oy + TH, z, vlat1, vlon1);
        static std::vector<Pt> pts;  // reused between frames
        for (const auto& a : zs) {
            if (a.minLat > vlat0 || a.maxLat < vlat1 || a.minLon > vlon1 || a.maxLon < vlon0) continue;
            if (u.set->isIgnoredClass(a.cls)) continue;
            bool inactive = u.asp->activationNow(a, n.utcSec, n.dateYmd) == nav::Activation::Inactive;
            pts.clear();
            for (size_t k = 0; k < a.lat.size(); k++) pts.push_back(pr.to(a.lat[k], a.lon[k]));
            PenScope red(inactive ? COL_NONE : COL_RED);
            // short dashes = airspace (the target line uses long dashes)
            c.polyline(pts.data(), (int)pts.size(), BLACK, inactive ? 1 : (isStrongClass(a) ? 4 : 3), true, inactive ? 4 : 6);
        }
    }
    // waypoints / landings
    if (u.wpts) {
        int shown = 0;
        for (const auto& w : u.wpts->all()) {
            Pt p = pr.to(w.lat, w.lon);
            if (p.x < -10 || p.x > W + 10 || p.y < TY - 10 || p.y > TY + TH + 10) continue;
            if (w.isLanding()) {
                c.fillRect(p.x - 10, p.y - 10, 20, 20, WHITE);
                c.rect(p.x - 8, p.y - 8, 16, 16, BLACK, 3);
            } else {
                c.fillCircle(p.x, p.y, 9, WHITE);
                c.circle(p.x, p.y, 7, BLACK, 3);
            }
            std::string nm = w.name.substr(0, 12);
            int tw = Canvas::textWidth(nm.c_str(), font_s);
            c.fillRect(p.x + 11, p.y - 12, tw + 6, 24, WHITE);
            c.text(p.x + 14, p.y + 8, nm, font_s, BLACK);
            if (++shown > 30) break;
        }
    }
    drawRouteOnMap(c, u, [&](double la, double lo) { return pr.to(la, lo); }, 0, TY, W, TY + TH);
    // flown track
    if (u.fc) {
        const auto& tr = u.fc->track();
        static std::vector<Pt> tp;  // reused between frames (the track grows every 2 s)
        tp.clear();
        tp.reserve(tr.size() + 1);
        for (auto& p : tr) tp.push_back(pr.to(p.lat, p.lon));
        if (n.fix) tp.push_back(pr.to(n.lat, n.lon));
        c.polyline(tp.data(), (int)tp.size(), BLACK, 3);
    }
    Pt me = pr.to(lat, lon);
    if (n.homeSet) {
        Pt h = pr.to(n.homeLat, n.homeLon);
        c.fillCircle(h.x, h.y - 2, 19, WHITE);
        drawHome(c, h);
    }
    if (n.tgtValid && n.fix) {
        Pt t = pr.to(n.tgtLat, n.tgtLon);
        c.line(me.x, me.y, t.x, t.y, BLACK, 3, 20);
        if (n.tgtKind != nav::TargetKind::Home) {
            c.fillCircle(t.x, t.y, 10, WHITE);
            c.fillCircle(t.x, t.y, 7, BLACK);
        }
    }
    if (!stale) drawTrafficOnMap(c, u, [&](double la, double lo) { return pr.to(la, lo); }, 0.f, 0, TY, W, TY + TH);
    if (n.fix) {
        c.fillCircle(me.x, me.y, 26, WHITE);
        c.circle(me.x, me.y, 26, BLACK, 1);
        c.arrow(me.x, me.y, 44, n.trackDeg, BLACK);
    } else if (haveLast) {  // last known position: dashed ring, no direction
        c.fillCircle(me.x, me.y, 30, WHITE);
        c.circle(me.x, me.y, 26, BLACK, 5, 8);
        c.fillCircle(me.x, me.y, 7, BLACK);
    } else {
        c.fillCircle(me.x, me.y, 10, WHITE);
        drawHome(c, me);
    }

    // corner boxes
    // top-left: altitude
    topoBox(c, 0, TY);
    label(c, 14, TY + 40, TR("WYS", "ALT"));
    valueUnit(c, BOXW - 4, TY + 44, fmtInt(n.altMsl), font_m, "m");
    label(c, 14, TY + 82, "AGL");
    valueUnit(c, BOXW - 4, TY + 86, fmtInt(std::isnan(n.aglTerrain) ? n.aglTakeoff : n.aglTerrain), font_m, "m");
    // top-right: speed + track
    topoBox(c, W - BOXW, TY);
    label(c, W - BOXW + 6, TY + 40, "GS");
    valueUnit(c, W - 14, TY + 44, n.fix ? fmtInt(n.gsKmh) : "––", font_m, "km/h");
    label(c, W - BOXW + 6, TY + 82, TR("KURS", "TRACK"));
    c.text(W - 14, TY + 86, n.fix ? fmtDeg(n.trackDeg) : "––", font_m, BLACK, RIGHT);
    // bottom-left: vario + wind
    const int BY = TY + TH - BOXH;
    topoBox(c, 0, BY);
    label(c, 14, BY + 32, "VARIO");
    valueUnit(c, BOXW - 4, BY + 36, fmtSigned1(n.vario1s), font_m, "m/s");
    // wind: hollow arrow = where the wind blows to (north up)
    if (n.wind.valid) {
        c.arrow(34, BY + 64, 36, n.wind.fromDeg + 180.f, BLACK, true);
        valueUnit(c, BOXW - 4, BY + 80, fmtInt(n.wind.speedKmh), font_m, "km/h");
    } else {
        label(c, 14, BY + 76, TR("WIATR", "WIND"));
        c.text(BOXW - 4, BY + 80, "––", font_m, BLACK, RIGHT);
    }
    // bottom-right: nearest airspace
    topoBox(c, W - BOXW, BY);
    if (stale) {
        label(c, W - BOXW + 6, BY + 32, TR("STREFY", "AIRSPACE"));
        c.text(W - BOXW + 6, BY + 72, TR("brak GPS", "no GPS"), font_sb, BLACK);
    } else if (u.hits && !u.hits->empty() && u.asp && u.hits->front().idx >= 0 &&
        u.hits->front().idx < (int)u.asp->zones().size()) {
        const nav::AirspaceHit& h = u.hits->front();
        const nav::Airspace& a = u.asp->zones()[h.idx];
        c.text(W - BOXW + 6, BY + 28, trunc(a.name, font_s, BOXW - 22), font_s, BLACK);
        if (h.insideH && h.vpos == nav::VertPos::Inside) {
            pill(c, W - BOXW + 2, BY + 38, W - 14, BY + 76, TR("W STREFIE!", "INSIDE!"));
        } else if (h.insideH) {
            char b[32];
            std::snprintf(b, sizeof b, "%s %d m", h.vpos == nav::VertPos::Below ? TR("pod", "below") : TR("nad", "above"), (int)h.vertMarginM);
            c.text(W - 14, BY + 76, b, font_sb, BLACK, RIGHT);
        } else {
            c.arrow(W - BOXW + 28, BY + 60, 34, h.bearingDeg, BLACK);
            valueUnit(c, W - 14, BY + 78, fmtDistKm(h.distM), font_m, "km");
        }
    } else {
        label(c, W - BOXW + 6, BY + 32, TR("STREFY", "AIRSPACE"));
        c.text(W - BOXW + 6, BY + 72, (u.asp && u.asp->zones().empty()) ? TR("brak danych", "no data") : TR("brak w pobliżu", "none nearby"), font_sb, BLACK);
    }

    // scale bar + zoom level, bottom centre
    {
        double mpp = nav::topoMetresPerPixel(lat, z);
        if (!(mpp > 0.01)) mpp = 0.01;  // polar / invalid latitude
        static const float steps[] = {10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000};
        float m = steps[0];
        for (float s : steps)
            if (s / mpp <= 190) m = s;
        int len = std::max(2, std::min(190, (int)std::lround(m / mpp)));
        char b[32];
        if (m < 1000) std::snprintf(b, sizeof b, "%d m", (int)m);
        else std::snprintf(b, sizeof b, "%d km", (int)(m / 1000));
        std::string t = std::string(b) + "   N↑  z" + std::to_string(z);
        int tw = Canvas::textWidth(t.c_str(), font_s);
        int bx = BOXW + 14, y = TY + TH - 12;
        c.fillRect(bx - 6, y - 32, len + tw + 30, 44, WHITE);
        c.fillRect(bx, y - 4, len, 6, BLACK);
        c.vline(bx, y - 14, 18, BLACK);
        c.vline(bx + len - 1, y - 14, 18, BLACK);
        c.text(bx + len + 12, y + 2, t, font_s, BLACK);
    }
    int noteY = TY + 6;
    if (stale) {  // black banner: this is not the current position
        const char* t1 = TR("BRAK SYGNAŁU GPS", "NO GPS SIGNAL");
        const char* t2 = TR("mapa z ostatniej znanej pozycji", "map at the last known position");
        int tw = std::max(Canvas::textWidth(t1, font_m), Canvas::textWidth(t2, font_s));
        int bw = tw + 40, bx = W / 2 - bw / 2;
        c.fillRoundRect(bx, noteY, bw, 74, kCardR, BLACK);
        c.text(W / 2, noteY + 36, t1, font_m, WHITE, CENTER);
        c.text(W / 2, noteY + 64, t2, font_s, WHITE, CENTER);
        noteY += 82;
    }
    if (note) {
        int tw = Canvas::textWidth(note, font_sb);
        c.fillRect(W / 2 - tw / 2 - 12, noteY, tw + 24, 40, WHITE);
        c.rect(W / 2 - tw / 2 - 12, noteY, tw + 24, 40, BLACK, 2);
        c.text(W / 2, noteY + 30, note, font_sb, BLACK, CENTER);
    }
}

// USB mass-storage mode: SD card is a drive on the PC
void drawUsbDisk(Canvas& c, const UiContext& u, bool host) {
    c.clear(WHITE);
    drawStatusBar(c, SCR_SYSTEM, u, TR("TRYB USB", "USB MODE"));
    c.text(W / 2, 130, TR("Karta SD jako dysk USB", "SD card as a USB drive"), font_m, BLACK, CENTER);
    c.text(W / 2, 190, host ? TR("Komputer połączony – kopiuj pliki", "Computer connected – copy the files") : TR("Podłącz kabel USB-C do komputera", "Connect a USB-C cable to a computer"), font_sb, BLACK,
           CENTER);
    const char* lines[] = {TR("mapy podkładowe:  maps/<obszar>/…", "base maps:  maps/<area>/…"),
                                  TR("strefy: airspace/    punkty: waypoints/", "airspace: airspace/    waypoints: waypoints/"),
                                  TR("trasa: route/    teren: terrain/", "route: route/    terrain: terrain/"),
                                  TR("Po skopiowaniu: wysuń (odmontuj) dysk w PC,", "When done: eject the drive on the computer,"),
                                  TR("potem przytrzymaj KEY – powrót i wczytanie danych.", "or hold KEY – back to normal, data reloaded.")};
    int y = 260;
    for (const char* l : lines) {
        c.text(80, y, l, font_sb, BLACK);
        y += 40;
    }
    c.text(W / 2, 520, TR("Zapis lotu wstrzymany – nie używaj tego trybu w locie", "Flight log closed – do not use this mode in flight"), font_s, BLACK, CENTER);
}

// ------------------------------------------------------------------ USB power: mode question / charging
static constexpr int kAskY = 168, kAskH = 214;

static int askButtons(bool files) { return files ? 3 : 2; }

int usbAskButtonAt(int x, int y, bool files) {
    if (y < kAskY || y > kAskY + kAskH) return -1;
    int n = askButtons(files), bw = (W - 8) / n;
    return std::max(0, std::min(n - 1, (x - 4) / bw));
}

void drawUsbAsk(Canvas& c, const UiContext& u, bool files, int sel, int secondsLeft, int def) {
    c.clear(WHITE);
    drawStatusBar(c, SCR_SYSTEM, u, "USB");
    c.text(W / 2, 100, TR("Podłączono zasilanie USB", "USB power connected"), font_l, BLACK, CENTER);
    c.text(W / 2, 142, TR("W jakim trybie pracować?", "Which mode?"), font_sb, BLACK, CENTER);
    const char* name[3] = {TR("NAWIGACJA", "NAVIGATION"), TR("ŁADOWANIE", "CHARGING"), TR("PLIKI", "FILES")};
    const char* d1[3] = {TR("normalna praca,", "normal operation,"), TR("tylko ekran ładowania,", "charging screen only,"),
                         TR("karta SD jako dysk", "SD card as a drive")};
    const char* d2[3] = {TR("np. z powerbankiem", "e.g. with a power bank"), TR("radio wyłączone", "radios off"),
                         TR("w komputerze", "on the computer")};
    int n = askButtons(files), bw = (W - 8) / n;
    for (int i = 0; i < n; i++) {
        int x = 4 + i * bw + 3, w = bw - 6;
        bool on = i == sel;
        if (on) {
            c.fillRoundRect(x, kAskY, w + 4, kAskH + 4, 20, BLACK);
        } else {
            c.fillRoundRect(x + 4, kAskY + 4, w, kAskH, 20, BLACK);
            c.fillRoundRect(x, kAskY, w, kAskH, 20, WHITE);
            c.roundRect(x, kAskY, w, kAskH, 20, BLACK, 3);
        }
        uint8_t fg = on ? WHITE : BLACK;
        int cx = x + w / 2;
        c.text(cx, kAskY + 82, name[i], font_m, fg, CENTER);
        c.text(cx, kAskY + 132, d1[i], font_s, fg, CENTER);
        c.text(cx, kAskY + 160, d2[i], font_s, fg, CENTER);
        if (i == def && secondsLeft >= 0) c.text(cx, kAskY + 200, TR("(domyślnie)", "(default)"), font_s, fg, CENTER);
    }
    char b[96];
    if (secondsLeft >= 0) {
        std::snprintf(b, sizeof b, TR("Za %d s: %s", "In %d s: %s"), secondsLeft, name[def]);
        c.text(W / 2, 436, b, font_m, BLACK, CENTER);
    }
    c.text(W / 2, 486, TR("Dotknij przycisku  ·  KLAWISZ: następny, przytrzymaj: wybierz",
                          "Tap a button  ·  KEY: next, hold: choose"), font_s, BLACK, CENTER);
    c.text(W / 2, 516, TR("W locie to pytanie się nie pojawia – nawigacja działa dalej.",
                          "Never asked in flight – navigation simply continues."), font_s, BLACK, CENTER);
}

void drawCharging(Canvas& c, const UiContext& u) {
    c.clear(WHITE);
    const SysInfo* s = u.sys;
    // Percentage and battery icon: state of charge from the BQ27220 fuel gauge (not from the voltage:
    // while charging, the charger holds the cell at ~4.2 V for the last 10-20 % - constant-voltage phase)
    int pct = s ? s->battPct : -1;
    const int bx = 300, by = 110, bw = 330, bh = 160;
    c.roundRect(bx, by, bw, bh, 26, BLACK, 6);
    c.fillRoundRect(bx + bw + 4, by + 46, 22, bh - 92, 8, BLACK);
    if (pct > 0) c.fillRoundRect(bx + 14, by + 14, std::max(16, (bw - 28) * std::min(100, pct) / 100), bh - 28, 16, BLACK);
    char b[96];
    std::snprintf(b, sizeof b, pct >= 0 ? "%d %%" : "? %%", pct);
    c.text(W / 2, 350, b, font_xl, BLACK, CENTER);
    // charger state
    const char* st = TR("ZASILANIE USB", "USB POWER");
    std::string sub;
    if (s) {
        if (s->chgStat == 3 || (!s->charging && pct >= 99)) st = TR("NAŁADOWANA", "FULL");
        else if (s->chgStat == 1) st = TR("ŁADOWANIE WSTĘPNE", "PRE-CHARGE");
        else if (s->charging || s->chgStat == 2) {
            st = TR("ŁADOWANIE", "CHARGING");
            if (s->battV >= 4.15f) sub = TR("końcówka: stałe napięcie 4,2 V, prąd maleje", "final phase: constant 4.2 V, current falling");
        }
    }
    c.text(W / 2, 74, st, font_m, BLACK, CENTER);
    if (!sub.empty()) c.text(W / 2, 100, sub, font_s, BLACK, CENTER);
    int y = 398;
    if (s && s->battV > 0) {
        std::snprintf(b, sizeof b, "%.2f V   %+d mA", (double)s->battV, s->battMa);
        if (s->battRemMah >= 0 && s->battFullMah > 0) {
            char m[40];
            std::snprintf(m, sizeof m, "   %d / %d mAh", s->battRemMah, s->battFullMah);
            std::strncat(b, m, sizeof b - std::strlen(b) - 1);
        }
        c.text(W / 2, y, b, font_sb, BLACK, CENTER);
        y += 34;
    }
    if (s && s->battMinToFull > 0 && s->chgStat != 3) {
        c.text(W / 2, y, TR("pełna za ok. ", "full in approx. ") + fmtDur(s->battMinToFull * 60.f), font_sb, BLACK, CENTER);
    }
    c.text(W / 2, 486, TR("Nawigacja wstrzymana, radio wyłączone.", "Navigation paused, radios off."), font_s, BLACK, CENTER);
    c.text(W / 2, 514, TR("Dotknij ekranu lub przytrzymaj KLAWISZ: nawigacja  ·  odłączenie USB: nawigacja",
                          "Tap the screen or hold KEY: navigation  ·  unplug USB: navigation"), font_s, BLACK, CENTER);
}

// ------------------------------------------------------------------ NAV
static void drawNav(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    const int cx = 265, cy = 292, R = 215;
    c.circle(cx, cy, R, BLACK, 3);
    for (int d = 0; d < 360; d += 10) {
        float a = (float)((d - n.trackDeg) * nav::kDeg2Rad);
        int len = d % 30 == 0 ? 22 : 10;
        for (int k = 0; k < len; k++) {
            int rr = R - 3 - k;
            c.px(cx + (int)(std::sin(a) * rr), cy - (int)(std::cos(a) * rr), BLACK);
            c.px(cx + (int)(std::sin(a) * rr) + 1, cy - (int)(std::cos(a) * rr), BLACK);
        }
        if (d % 90 == 0) {
            static const char* cardinal[] = {"N", "E", "S", "W"};
            c.text(cx + (int)(std::sin(a) * (R - 46)), cy - (int)(std::cos(a) * (R - 46)) + 12, cardinal[d / 90], font_m,
                   BLACK, CENTER);
        }
    }
    // lubber line (our track) at the top
    Pt tri[3] = {{cx - 14, cy - R - 16}, {cx + 14, cy - R - 16}, {cx, cy - R + 6}};
    c.fillPolygon(tri, 3, BLACK);
    if (n.tgtValid && n.fix) {
        float rel = (float)nav::wrap180(n.tgtBrg - n.trackDeg);
        c.arrow(cx, cy, 300, rel, BLACK);
        char b[24];
        if (std::fabs(rel) < 5) std::snprintf(b, sizeof b, "%s", TR("▲ na kursie", "▲ on course"));
        else std::snprintf(b, sizeof b, rel < 0 ? "◄ %d°" : "%d° ►", (int)std::fabs(rel));
        c.text(12, 530, b, font_m, BLACK);
    } else {
        c.text(cx, cy + 10, n.fix ? TR("brak celu", "no target") : TR("brak GPS", "no GPS"), font_m, BLACK, CENTER);
    }

    // right panel
    const int X = 540;
    card(c, X - 14, 44, W - 5, 227);
    card(c, X - 14, 233, W - 5, H - 5);
    const char* kind = "";
    char kb[32];
    switch (n.tgtKind) {
        case nav::TargetKind::Home: kind = TR("CEL: START (Go Home)", "TARGET: HOME (Go Home)"); break;
        case nav::TargetKind::Waypoint: kind = TR("CEL: PUNKT", "TARGET: WAYPOINT"); break;
        case nav::TargetKind::Landing: kind = TR("CEL: NAJBLIŻSZE LĄDOWISKO", "TARGET: NEAREST LANDING"); break;
        case nav::TargetKind::Point: kind = TR("CEL: PILOT (FANET)", "TARGET: PILOT (FANET)"); break;
        case nav::TargetKind::Route:
            std::snprintf(kb, sizeof kb, TR("TRASA: punkt %d / %d", "ROUTE: point %d / %d"), n.routeIdx + 1, n.routeLen);
            kind = kb;
            break;
    }
    label(c, X, 68, kind);
    c.text(X, 106, trunc(n.tgtValid ? n.tgtName : "––", font_m, W - X - 20), font_m, BLACK);
    label(c, X, 140, TR("ODLEGŁOŚĆ", "DISTANCE"));
    valueUnit(c, W - 16, 214, n.tgtValid ? fmtDistKm(n.tgtDistM) : "––", font_xl, "km");
    // 2x3 grid
    auto cell = [&](int col, int row, const char* l, const std::string& v) {
        int x = X + col * 206, y = 238 + row * 74;
        label(c, x, y + 22, l);
        c.text(x, y + 66, v, font_m, BLACK);
    };
    cell(0, 0, TR("KIERUNEK", "BEARING"), n.tgtValid ? fmtDeg(n.tgtBrg) : "––");
    cell(1, 0, TR("CZAS DOLOTU", "ETE"), fmtDur(n.tgtEteS));
    cell(0, 1, TR("PRZYLOT (lokal.)", "ETA (local)"),
         (n.tgtEteS >= 0 && n.timeValid) ? fmtClock(localSec(u) + (uint32_t)n.tgtEteS) : "––");
    char b[32];
    std::snprintf(b, sizeof b, "%.1f l", (double)n.tgtFuelArriveL);
    cell(1, 1, TR("PALIWO U CELU", "FUEL AT TARGET"), std::isnan(n.tgtFuelArriveL) ? "––" : b);
    std::snprintf(b, sizeof b, "%.1f", (double)n.tgtReqLD);
    cell(0, 2, TR("WYMAGANA L/D", "REQUIRED L/D"), std::isnan(n.tgtReqLD) ? "––" : b);
    std::snprintf(b, sizeof b, "%+d m", (int)std::lround(n.tgtArrivalAgl));
    cell(1, 2, TR("DOLOT ŚLIZGIEM", "FINAL GLIDE"), std::isnan(n.tgtArrivalAgl) ? "––" : b);
    c.text(X, 524, TR("BOOT długo = Go Home", "BOOT long = Go Home"), font_s, BLACK);
}

// ------------------------------------------------------------------ THERMAL
static void drawThermal(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    card(c, 4, 44, 479, H - 5);
    varioBar(c, 16, 58, 38, 464, n.vario1s, 5.f);
    label(c, 80, 72, n.altSource == nav::AltSource::Gps       ? "VARIO (GPS)"
                     : n.altSource == nav::AltSource::BlueFly ? "VARIO  BlueFly"
                                                              : "VARIO  m/s");
    c.text(466, 210, fmtSigned1(n.vario1s), font_xxl, BLACK, RIGHT);
    c.hline(80, 236, 386, BLACK);
    label(c, 80, 262, TR("średnio 30 s", "30 s average"));
    c.text(466, 320, fmtSigned1(n.varioAvg), font_l, BLACK, RIGHT);
    label(c, 80, 352, n.circling ? TR("KOMIN: zysk / średnio", "THERMAL: gain / avg") : TR("KOMIN (brak krążenia)", "THERMAL (not circling)"));
    char b[48];
    if (n.circling) {
        std::snprintf(b, sizeof b, "%+d m  %+.1f", (int)std::lround(n.thermalGainM), (double)n.thermalAvg);
        c.text(466, 404, b, font_l, BLACK, RIGHT);
    }
    label(c, 80, 440, TR("WYS. / NAD TERENEM", "ALT / AGL"));
    std::string alt = fmtInt(n.altMsl) + " / " + fmtInt(std::isnan(n.aglTerrain) ? n.aglTakeoff : n.aglTerrain) + " m";
    c.text(466, 490, alt, font_m, BLACK, RIGHT);
    if (n.wind.valid) {
        std::snprintf(b, sizeof b, TR("wiatr %d km/h z %s", "wind %d km/h from %s"), (int)std::lround(n.wind.speedKmh), fmtDeg(n.wind.fromDeg).c_str());
        c.text(80, 524, b, font_sb, BLACK);
    }

    // circle plot (track-up), last 90 s
    const int px0 = 490, cx = 720, cy = 290, R = 220;
    card(c, px0 - 5, 44, W - 5, H - 5);
    c.circle(cx, cy, R, BLACK, 3, 8);
    c.circle(cx, cy, R / 2, BLACK, 3, 8);
    if (u.fc && n.fix && !u.fc->recent().empty()) {
        const auto& r = u.fc->recent();
        nav::LocalProj pr;
        pr.init(n.lat, n.lon);
        float maxD = 150;
        for (auto& p : r) {
            float x, y;
            pr.toXY(p.lat, p.lon, x, y);
            maxD = std::max(maxD, std::hypot(x, y));
        }
        maxD = std::min(maxD, 1500.f);
        float sc = R / maxD;
            float a = n.trackDeg * (float)nav::kDeg2Rad, s = std::sin(a), co = std::cos(a);
        for (auto& p : r) {
            float x, y;
            pr.toXY(p.lat, p.lon, x, y);
            float rx = x * co - y * s, fy = x * s + y * co;
            int sx = cx + (int)(rx * sc), sy = cy - (int)(fy * sc);
            if (std::hypot((float)(sx - cx), (float)(sy - cy)) > R) continue;
            if (p.vario > 0.2f) c.fillCircle(sx, sy, 3 + (int)std::min(8.f, p.vario * 2.f), BLACK);
            else c.circle(sx, sy, 3, BLACK, 1);
        }
        std::snprintf(b, sizeof b, "Ø %d m", (int)(2 * maxD));
        c.text(W - 16, 526, b, font_s, BLACK, RIGHT);
    }
    c.fillCircle(cx, cy, 16, WHITE);
    c.arrow(cx, cy, 30, 0, BLACK);
    if (n.wind.valid) c.arrow(px0 + 50, 108, 64, n.wind.fromDeg + 180.f - n.trackDeg, BLACK, true);
    label(c, px0 + 10, 68, TR("wiatr", "wind"));
    label(c, W - 16, 68, TR("● = noszenie", "● = lift"), RIGHT);
}

// ------------------------------------------------------------------ AIRSPACE
static void drawAirspace(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    if (!u.asp || u.asp->zones().empty()) {
        c.text(W / 2, 220, TR("Brak danych stref", "No airspace data"), font_l, BLACK, CENTER);
        c.text(W / 2, 270, TR("Wgraj plik OpenAir (*.txt) do katalogu /airspace na karcie SD", "Copy an OpenAir file (*.txt) to /airspace on the SD card"), font_sb, BLACK, CENTER);
        return;
    }
    // table header
    const int rowH = 35, top = 44;
    card(c, 4, top, W - 5, 330);
    card(c, 4, 336, W - 5, H - 5);
    c.text(16, top + 24, TR("STREFA", "AIRSPACE"), font_s, BLACK);
    c.text(330, top + 24, TR("KL.", "CL."), font_s, BLACK);
    c.text(390, top + 24, TR("DÓŁ – GÓRA", "FLOOR – CEILING"), font_s, BLACK);
    c.text(785, top + 24, TR("ODL.", "DIST"), font_s, BLACK, RIGHT);
    c.text(944, top + 24, "STATUS", font_s, BLACK, RIGHT);
    c.hline(6, top + 32, W - 12, BLACK);
    int rows = 0;
    if (u.hits) {
        for (const auto& h : *u.hits) {
            if (rows >= 7) break;
            if (h.idx < 0 || h.idx >= (int)u.asp->zones().size()) continue;
            const nav::Airspace& a = u.asp->zones()[h.idx];
            int y = top + 34 + rows * rowH;
            c.text(16, y + 26, trunc(a.name, font_sb, 304), font_sb, BLACK);
            c.text(330, y + 26, a.cls.substr(0, 4), font_sb, BLACK);
            c.text(390, y + 26, a.lower.label() + " – " + a.upper.label(), font_sb, BLACK);
            char b[32];
            if (h.insideH) std::snprintf(b, sizeof b, "%s %dm", h.vpos == nav::VertPos::Below ? TR("pod", "below") : TR("nad", "above"), (int)h.vertMarginM);
            else std::snprintf(b, sizeof b, "%s km", fmtDistKm(h.distM).c_str());
            if (h.insideH && h.vpos == nav::VertPos::Inside) std::snprintf(b, sizeof b, "%s", TR("W ŚRODKU", "INSIDE"));
            c.text(785, y + 26, b, font_sb, BLACK, RIGHT);
            if (!h.insideH) {
                float rel = (float)nav::wrap180(h.bearingDeg - n.trackDeg);
                c.arrow(806, y + 18, 26, rel, BLACK);
            }
            std::string st = activationLabel(u.asp->activationNow(a, n.utcSec, n.dateYmd));
            if (h.timeToEntryS >= 0) st = TR("za ", "in ") + fmtDur(h.timeToEntryS, false);
            c.text(944, y + 26, st, font_s, BLACK, RIGHT);
            if (h.level == 2) c.invertRoundRect(8, y, W - 16, rowH - 1, 10);
            else if (h.level == 1) c.roundRect(8, y, W - 16, rowH - 1, 10, BLACK, 3);
            rows++;
        }
    }
    if (rows == 0) c.text(W / 2, top + 120, TR("Brak stref w promieniu 20 km", "No airspace within 20 km"), font_m, BLACK, CENTER);

    // vertical profile along track (10 km)
    const int PX = 80, PY = 345, PW = 860, PH = 184;
    if (!n.fix) {
        c.text(W / 2, PY + 100, TR("Profil: brak GPS", "Profile: no GPS"), font_sb, BLACK, CENTER);
        return;
    }
    const int NS = 60;
    const float distM = 10000.f;
    float ground[NS + 1];
    float gmin = 1e9f, gmax = -1e9f;
    nav::LatLon pts[NS + 1];
    for (int i = 0; i <= NS; i++) {
        pts[i] = nav::destination({n.lat, n.lon}, n.trackDeg, distM * i / NS);
        ground[i] = u.terrain ? u.terrain->elevation(pts[i].lat, pts[i].lon) : NAN;
        if (!std::isnan(ground[i])) { gmin = std::min(gmin, ground[i]); gmax = std::max(gmax, ground[i]); }
    }
    float alt = std::isnan(n.altMsl) ? 0 : n.altMsl;
    float lo = gmin < 1e8f ? std::max(0.f, gmin - 50) : std::max(0.f, alt - 600);
    float hi = std::max(alt + 400.f, lo + 800.f);
    auto Y = [&](float h) { return PY + PH - (int)((h - lo) / (hi - lo) * PH); };
    auto X = [&](int i) { return PX + i * PW / NS; };
    // zones crossing the path
    if (u.hits) {
        for (const auto& h : *u.hits) {
            if (h.distM > distM || h.idx < 0 || h.idx >= (int)u.asp->zones().size()) continue;
            int start = -1;
            for (int i = 0; i <= NS + 1; i++) {
                bool in = i <= NS && u.asp->contains(h.idx, pts[i].lat, pts[i].lon);
                if (in && start < 0) start = i;
                if (!in && start >= 0) {
                    int x0 = X(start), x1 = X(i - 1) + 2;
                    int yt = std::max(PY, Y(std::min(h.ceilMsl, hi)));
                    int yb = std::min(PY + PH, Y(std::max(h.floorMsl, lo)));
                    if (yb > yt) {
                        c.fillRect(x0, yt, x1 - x0, yb - yt, BLACK, h.active ? HATCH : HATCH_SPARSE);
                        c.rect(x0, yt, x1 - x0, yb - yt, BLACK, 2);
                        const auto& a = u.asp->zones()[h.idx];
                        int tw = Canvas::textWidth(a.name.substr(0, 12).c_str(), font_s);
                        c.fillRect(x0 + 2, yt + 2, tw + 6, 22, WHITE);
                        c.text(x0 + 5, yt + 20, a.name.substr(0, 12), font_s, BLACK);
                    }
                    start = -1;
                }
            }
        }
    }
    // terrain
    if (gmin < 1e8f) {
        std::vector<Pt> poly;
        for (int i = 0; i <= NS; i++) poly.push_back({X(i), Y(std::isnan(ground[i]) ? lo : ground[i])});
        poly.push_back({X(NS), PY + PH});
        poly.push_back({X(0), PY + PH});
        c.fillPolygon(poly.data(), (int)poly.size(), BLACK, DOTS);
        c.polyline(poly.data(), NS + 1, BLACK, 2);
    } else {
        c.text(PX + PW / 2, PY + PH - 44, TR("brak mapy terenu (/terrain/*.hgt)", "no terrain data (/terrain/*.hgt)"), font_s, BLACK, CENTER);
    }
    // glide line + own altitude
    float ld = u.set->glideRatio;
    c.line(X(0), Y(alt), X(NS), Y(alt - distM / ld), BLACK, 2, 8);
    Pt me[3] = {{PX - 18, Y(alt) - 10}, {PX - 18, Y(alt) + 10}, {PX, Y(alt)}};
    c.fillPolygon(me, 3, BLACK);
    // axes
    c.vline(PX, PY, PH, BLACK);
    c.hline(PX, PY + PH, PW, BLACK);
    c.text(PX - 4, PY + 18, fmtInt(hi), font_s, BLACK, RIGHT);
    c.text(PX - 4, PY + PH, fmtInt(lo), font_s, BLACK, RIGHT);
    for (int k = 1; k <= 2; k++) {
        int x = PX + PW * k / 2;
        const char* t = k == 1 ? "5 km" : "10 km";
        int tw = Canvas::textWidth(t, font_s);
        c.vline(x - 1, PY + PH - 10, 10, BLACK);
        c.fillRect(x - tw - 8, PY + PH - 30, tw + 6, 22, WHITE);
        c.text(x - 4, PY + PH - 12, t, font_s, BLACK, RIGHT);
    }
}

// ------------------------------------------------------------------ FUEL
FuelButton fuelButtonAt(int x, int y) {
    if (y < 430 || y > 535) return FB_NONE;
    int i = x / 240;
    return (FuelButton)std::max(0, std::min(3, i));
}

static void drawFuel(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    const nav::Settings& s = *u.set;
    card(c, 4, 44, 494, 418);
    card(c, 500, 44, W - 5, 418);
    label(c, 20, 70, TR("ZAPAS CZASU LOTU", "ENDURANCE"));
    if (!s.profile.empty()) c.text(478, 70, trunc(s.profile, font_s, 200), font_s, BLACK, RIGHT);
    valueUnit(c, 470, 200, fmtDur(n.enduranceMin * 60.f), font_xxl, "h");
    char b[64];
    std::snprintf(b, sizeof b, TR("%.1f l  (start %.1f l)", "%.1f l  (takeoff %.1f l)"), (double)n.fuelLeftL, (double)s.fuelStartL);
    c.text(20, 262, b, font_m, BLACK);
    // gauge
    c.roundRect(20, 280, 450, 46, 23, BLACK, 3);
    const float cap = std::max(s.tankL, s.fuelStartL);  // gauge = the tank
    float frac = cap > 0 ? n.fuelLeftL / cap : 0;
    c.fillRoundRect(26, 286, (int)(438 * std::max(0.f, std::min(1.f, frac))), 34, 17, BLACK);
    float resFrac = cap > 0 ? (s.fuelReserveMin / 60.f * s.fuelFlowLph) / cap : 0;
    int rx = 26 + (int)(438 * std::min(1.f, resFrac));
    c.vline(rx, 272, 62, BLACK);
    c.vline(rx + 1, 272, 62, BLACK);
    c.text(rx, 352, TR("rezerwa", "reserve"), font_s, BLACK, CENTER);
    std::snprintf(b, sizeof b, TR("Zużyto: %.2f l", "Used: %.2f l"), (double)n.fuelUsedL);
    c.text(20, 400, b, font_sb, BLACK);
    if (!n.engineOn) c.text(478, 400, TR("licznik stoi", "counter stopped"), font_sb, BLACK, RIGHT);

    const int X = 520;
    auto row = [&](int y, const char* l, const std::string& v) {
        label(c, X, y, l);
        c.text(W - 18, y + 4, v, font_m, BLACK, RIGHT);
        c.hline(X, y + 16, W - X - 22, BLACK);
    };
    std::snprintf(b, sizeof b, "%.1f l/h", (double)s.fuelFlowLph);
    std::string flowLab = TR("Zużycie", "Fuel flow");
    if (u.fuel && u.fuel->n > 0) {
        char l[48];
        std::snprintf(l, sizeof l, TR("Zużycie (z %d lot.)", "Fuel flow (%d flights)"), u.fuel->n);
        flowLab = l;
    }
    row(84, flowLab.c_str(), b);
    std::snprintf(b, sizeof b, "%d min", (int)s.fuelReserveMin);
    row(140, TR("Rezerwa", "Reserve"), b);
    // return speed: trimmers open when that needs less fuel (learned speeds / consumption)
    float rv = n.returnFast ? s.trimFastKmh : (s.trimSlowKmh > 10 ? s.trimSlowKmh : s.cruiseKmh);
    std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(rv));
    row(196, n.returnFast ? TR("Powrót, trymery otw.", "Return, trims open") : TR("Prędkość powrotu", "Return speed"), b);
    std::snprintf(b, sizeof b, "%.1f l", (double)n.returnNeedL);
    row(252, TR("Paliwo na powrót + rez.", "Fuel to home + res."), n.homeSet ? b : "––");
    row(308, TR("Czas powrotu", "Time to home"), n.homeSet ? fmtDur(n.homeEteS) : "––");
    if (n.homeSet) {
        if (n.returnMarginMin < 0) {
            pill(c, X - 6, 334, W - 16, 408, TR("WRACAJ!", "TURN BACK!"), font_l);
        } else {
            label(c, X, 360, TR("Margines powrotu", "Return margin"));
            std::snprintf(b, sizeof b, "+%s", fmtDur(n.returnMarginMin * 60.f).c_str());
            c.text(W - 18, 402, b, font_l, BLACK, RIGHT);
        }
    }
    // touch buttons
    const char* labels[4] = {"–0.1 l", "+0.1 l", "", ""};
    for (int i = 0; i < 4; i++) {
        // rounded button with a 4 px "shadow" (looks pressable); ENGINE OFF is shown filled black
        int x = i * 240 + 4;
        bool on = i == 3 && !n.engineOn;
        std::string t = i == 2 ? TR("PEŁNY BAK", "FULL TANK") : (i == 3 ? (n.engineOn ? TR("SILNIK: PRACUJE", "ENGINE: ON") : TR("SILNIK: WYŁ.", "ENGINE: OFF")) : labels[i]);
        if (on) {
            c.fillRoundRect(x + 2, 428, 226, 104, 16, BLACK);
        } else {
            c.fillRoundRect(x + 6, 432, 222, 103, 16, BLACK);
            c.fillRoundRect(x + 2, 428, 222, 102, 16, WHITE);
            c.roundRect(x + 2, 428, 222, 102, 16, BLACK, 3);
        }
        c.text(x + 113, i == 2 ? 476 : 488, t, i < 2 ? font_m : font_sb, on ? WHITE : BLACK, CENTER);
        if (i == 2) {
            std::snprintf(b, sizeof b, "%.1f l", (double)s.tankL);
            c.text(x + 113, 508, b, font_s, BLACK, CENTER);
        }
    }
}

// ------------------------------------------------------------------ SYSTEM
// ParaNav Phone: what matters on a phone (no SD card, I2C, USB, phone link, RAM)
static void drawSystemPhone(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    const SysInfo& s = *u.sys;
    char b[128];
    int y = 76;
    auto line = [&](int x, const char* l, const std::string& v) {
        int lw = c.text(x, y, l, font_s, BLACK);
        c.text(x + 450, y, trunc(v, font_sb, 450 - lw - 14), font_sb, BLACK, RIGHT);
        y += 34;
    };
    c.text(14, y - 4, TR("TELEFON / GPS / BARO", "PHONE / GPS / BARO"), font_sb, BLACK);
    y += 32;
    std::snprintf(b, sizeof b, "%d %%%s", s.battPct, s.charging ? TR("  ładowanie", "  charging") : "");
    line(14, TR("Bateria telefonu", "Phone battery"), s.battPct >= 0 ? b : "––");
    if (n.fix) std::snprintf(b, sizeof b, TR("3D  sat %d  ±%d m", "3D  sat %d  ±%d m"), n.sats, (int)std::lround(n.hdop * 5));
    else std::snprintf(b, sizeof b, TR("szukam…  sat %d", "searching…  sat %d"), n.sats);
    line(14, "GPS", b);
    std::snprintf(b, sizeof b, "%.5f  %.5f", n.lat, n.lon);
    line(14, TR("Pozycja", "Position"), n.fix ? b : "––");
    {
        const char* st[] = {TR("wyłączony", "off"), TR("szukam…", "scanning…"), TR("łączę…", "connecting…"), TR("połączony", "connected"), TR("błąd", "error")};
        std::string v = st[std::max(0, std::min(4, s.bfState))];
        if (s.bfState == 4 && !s.bfError.empty()) v = s.bfError;
        if (s.bfState == 3 && s.bfBattPct >= 0) v += "  " + std::to_string(s.bfBattPct) + "%";
        line(14, "BlueFly", v);
    }
    {
        const char* src = n.altSource == nav::AltSource::BlueFly ? "BlueFly" : TR("brak – wysokość z GPS", "none – GPS altitude");
        if (n.baroOk) std::snprintf(b, sizeof b, "%s %.1f hPa", src, (double)n.pressHpa);
        else std::snprintf(b, sizeof b, "%s", src);
        line(14, TR("Barometr", "Barometer"), b);
    }
    std::snprintf(b, sizeof b, "%.1f hPa %s", (double)u.set->qnhHpa, n.qnhCalibrated ? TR("(skalibr.)", "(calibr.)") : TR("(domyśl.)", "(default)"));
    line(14, "QNH", b);
    line(14, TR("Wysokość", "Altitude"), "GPS " + (n.fix ? fmtInt(n.gpsAlt) : std::string("–")) + " / baro " +
                             (n.baroOk ? fmtInt(n.altMsl) : std::string("–")) + " m");
    std::snprintf(b, sizeof b, "%d m", (int)std::lround(n.groundMsl));
    line(14, TR("Teren pod Tobą", "Terrain below you"), std::isnan(n.groundMsl) ? "––" : b);
    {
        std::string v;
        if (s.fanetState == 0) v = TR("wyłączony", "off");
        else if (s.fanetState == 3) v = s.fanetErr.empty() ? TR("brak internetu", "no internet") : s.fanetErr;
        else v = TR("odbiór  ·  ", "receiving  ·  ") + std::to_string(s.fanetRxCount) + TR(" pozycji", " positions");
        line(14, TR("Ruch OGN (internet)", "OGN traffic (internet)"), v);
    }
    {
        std::string fn = s.logFile.substr(s.logFile.find_last_of('/') + 1);
        if (fn.size() > 15) fn = fn.substr(fn.size() - 10);  // "NAV-01.igc"
        line(14, TR("Zapis lotu", "Flight log"), s.recording ? fn : TR("nie", "no"));
    }

    card(c, 4, 44, 476, H - 5);
    card(c, 484, 44, W - 5, H - 5);
    y = 76;
    c.text(494, y - 4, TR("DANE", "DATA"), font_sb, BLACK);
    y += 32;
    std::snprintf(b, sizeof b, TR("%d (%d pkt)", "%d (%d pts)"), s.airspaceZones, s.airspacePoints);
    line(494, TR("Strefy", "Airspace"), b);
    line(494, TR("Plik stref", "Airspace file"), s.airspaceFiles.empty() ? TR("brak", "none") : s.airspaceFiles);
    if (s.activationEntries >= 0)
        std::snprintf(b, sizeof b, TR("%d wpisów, %u", "%d entries, %u"), s.activationEntries, (unsigned)s.activationDate);
    else
        std::snprintf(b, sizeof b, "%s", TR("brak pliku", "no file"));
    line(494, TR("Aktywacje", "Activations"), b);
    line(494, TR("Punkty / trasa", "Waypoints / route"), std::to_string(s.waypoints) + " / " + std::to_string(s.routePoints));
    {
        std::string v = std::to_string(s.terrainTiles) + " / ";
        if (s.topoAreas == 0) v += TR("brak map", "no maps");
        else if (!s.topoArea.empty()) v += s.topoArea + (s.topoAreas > 1 ? " +" + std::to_string(s.topoAreas - 1) : "");
        else v += std::to_string(s.topoAreas) + TR(" obsz.", " areas");
        line(494, TR("Teren / mapa", "Terrain / map"), v);
    }
    line(494, TR("Ostatnio wgrane", "Last installed"), s.phoneLast.empty() ? "–" : s.phoneLast);
    line(494, TR("Wersja", "Version"), s.version);
    // the folder: label on its own line, the path below (long)
    c.text(494, y, TR("Folder danych (menedżer plików):", "Data folder (file manager):"), font_s, BLACK);
    y += 30;
    std::string dir = s.dataDir;
    const std::string pre = "/storage/emulated/0/";
    if (dir.rfind(pre, 0) == 0) dir = TR("pamięć wewn. / ", "internal storage / ") + dir.substr(pre.size());
    c.text(494, y, trunc(dir, font_sb, 450), font_sb, BLACK);
    y += 34;
    for (size_t i = 0; i < s.loadErrors.size() && i < 2 && y < H - 12; i++) {
        c.text(494, y, trunc(s.loadErrors[i], font_s, 440), font_s, BLACK);
        y += 26;
    }
}

static void drawSystem(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    const SysInfo& s = *u.sys;
    if (s.phone) {
        drawSystemPhone(c, u);
        return;
    }
    char b[96];
    int y = 76;
    auto line = [&](int x, const char* l, const std::string& v) {
        int lw = c.text(x, y, l, font_s, BLACK);
        c.text(x + 450, y, trunc(v, font_sb, 450 - lw - 14), font_sb, BLACK, RIGHT);
        y += 31;
    };
    c.text(14, y - 4, TR("BATERIA / GPS / BARO", "BATTERY / GPS / BARO"), font_sb, BLACK);
    y += 30;
    std::snprintf(b, sizeof b, "%d %%  %.2f V", s.battPct, (double)s.battV);
    line(14, TR("Bateria", "Battery"), b);
    std::snprintf(b, sizeof b, "%+d mA %s", s.battMa, s.charging ? TR("(ładowanie)", "(charging)") : "");
    line(14, TR("Prąd", "Current"), b);
    line(14, TR("Czas pracy (szac.)", "Runtime (est.)"), s.battMinLeft >= 0 ? fmtDur(s.battMinLeft * 60.f) : "––");
    line(14, TR("Pomiar baterii", "Battery gauge"), s.battSource);
    line(14, TR("Moduł GPS", "GPS module"), s.gpsModule);
    std::snprintf(b, sizeof b, "%s  sat %d  HDOP %.1f", n.fix ? "3D" : TR("brak", "none"), n.sats, (double)n.hdop);
    line(14, "Fix", b);
    std::snprintf(b, sizeof b, "%.5f  %.5f", n.lat, n.lon);
    line(14, TR("Pozycja", "Position"), b);
    std::snprintf(b, sizeof b, TR("%u / błędy %u", "%u / errors %u"), (unsigned)s.gpsSentences, (unsigned)s.gpsCsErr);
    line(14, TR("Zdania NMEA", "NMEA sentences"), b);
    {
        const char* src = n.altSource == nav::AltSource::Wired     ? TR("kabel", "cable")
                          : n.altSource == nav::AltSource::BlueFly ? "BlueFly"
                                                                    : TR("brak – GPS", "none – GPS");
        if (n.baroOk && n.altSource == nav::AltSource::Wired)  // + filter: skipped during refresh / rejected jumps
            std::snprintf(b, sizeof b, "%s %.1f hPa  F %u/%u", src, (double)n.pressHpa, (unsigned)s.baroBlanked,
                          (unsigned)s.baroSpikes);
        else if (n.baroOk)
            std::snprintf(b, sizeof b, "%s %.1f hPa", src, (double)n.pressHpa);
        else
            std::snprintf(b, sizeof b, "%s", src);
        line(14, TR("Barometr", "Barometer"), b);
    }
    {
        const char* st[] = {TR("wyłączony", "off"), TR("szukam…", "scanning…"), TR("łączę…", "connecting…"), TR("połączony", "connected"), TR("błąd", "error")};
        std::string v = st[std::max(0, std::min(4, s.bfState))];
        if (s.bfState == 4 && !s.bfError.empty()) v = s.bfError;
        if (s.bfState == 3) {
            char bb[48];
            if (s.bfBattPct >= 0) std::snprintf(bb, sizeof bb, " %d%%", s.bfBattPct);
            else if (s.bfBattV > 0) std::snprintf(bb, sizeof bb, " %.2fV", (double)s.bfBattV);
            else bb[0] = 0;
            v += bb;
            std::snprintf(bb, sizeof bb, " %ddBm", s.bfRssi);
            v += bb;
        }
        line(14, "BlueFly", v);
    }
    {
        const char* ps[] = {TR("wyłączony", "off"), TR("czeka", "waiting"), TR("połączony", "connected"), TR("odbiór", "receiving")};
        std::string v = ps[std::max(0, std::min(3, s.phoneState))];
        if (s.phoneState == 3) v += " " + std::to_string((int)std::lround(s.phoneProgress * 100)) + "%";
        line(14, TR("Telefon", "Phone"), v);
    }
    std::snprintf(b, sizeof b, "%.1f hPa %s", (double)u.set->qnhHpa, n.qnhCalibrated ? TR("(skalibr.)", "(calibr.)") : TR("(domyśl.)", "(default)"));
    line(14, "QNH", b);
    line(14, TR("Wysokość", "Altitude"), "GPS " + (n.fix ? fmtInt(n.gpsAlt) : std::string("–")) + " / baro " +
                             (n.baroOk ? fmtInt(n.altMsl) : std::string("–")) + " m");
    std::snprintf(b, sizeof b, "%d m", (int)std::lround(n.groundMsl));
    line(14, TR("Teren pod Tobą", "Terrain below you"), std::isnan(n.groundMsl) ? "––" : b);

    card(c, 4, 44, 476, H - 5);
    card(c, 484, 44, W - 5, H - 5);
    y = 76;
    c.text(494, y - 4, TR("KARTA SD / DANE", "SD CARD / DATA"), font_sb, BLACK);
    y += 30;
    std::snprintf(b, sizeof b, TR("%s  wolne %.0f MB", "%s  free %.0f MB"), s.sdOk ? "OK" : TR("BRAK!", "MISSING!"), (double)s.sdFreeMb);
    line(494, TR("Karta SD", "SD card"), b);
    std::snprintf(b, sizeof b, TR("%d (%d pkt)", "%d (%d pts)"), s.airspaceZones, s.airspacePoints);
    line(494, TR("Strefy", "Airspace"), b);
    if (s.activationEntries >= 0)
        std::snprintf(b, sizeof b, TR("%d wpisów, %u", "%d entries, %u"), s.activationEntries, (unsigned)s.activationDate);
    else
        std::snprintf(b, sizeof b, "%s", TR("brak pliku", "no file"));
    line(494, TR("Aktywacje", "Activations"), b);
    line(494, TR("Punkty / trasa", "Waypoints / route"), std::to_string(s.waypoints) + " / " + std::to_string(s.routePoints));
    {
        std::string v = std::to_string(s.terrainTiles) + " / ";
        if (s.topoAreas == 0) v += TR("brak map", "no maps");
        else if (!s.topoArea.empty()) v += s.topoArea + (s.topoAreas > 1 ? " +" + std::to_string(s.topoAreas - 1) : "");
        else v += std::to_string(s.topoAreas) + TR(" obsz.", " areas");
        line(494, TR("Teren / mapa", "Terrain / map"), v);
    }
    {
        std::string fn = s.logFile.substr(s.logFile.find_last_of('/') + 1);
        if (fn.size() > 15) fn = fn.substr(fn.size() - 10);  // "NAV-01.igc"
        line(494, TR("Zapis lotu", "Flight log"), s.recording ? fn : TR("nie", "no"));
    }
    // free RAM / PSRAM [kB] and the number of free PSRAM fragments ("fr", grows with fragmentation)
    std::snprintf(b, sizeof b, "%u/%uk %ufr", (unsigned)s.freeHeapKb, (unsigned)s.freePsramKb,
                  (unsigned)s.psramFreeBlocks);
    line(494, TR("RAM/PSRAM", "RAM/PSRAM"), b);
    {
        std::string v;
        if (s.fanetState == 0) v = TR("wyłączony", "off");
        else if (s.fanetState == 3) v = s.fanetErr.empty() ? TR("błąd", "error") : s.fanetErr;
        else {
            std::snprintf(b, sizeof b, "%s tx %u rx %u", s.fanetId.c_str(), (unsigned)s.fanetTxCount,
                          (unsigned)s.fanetRxCount);
            v = b;
        }
        line(494, "FANET", v);
    }
    // version + slowest screen redraw in the last 10 s (diagnostics of a sluggish UI)
    std::snprintf(b, sizeof b, TR("%s  rys. %u ms", "%s  draw %u ms"), s.version.c_str(), (unsigned)s.renderMaxMs);
    line(494, TR("Wersja", "Version"), b);
    line(494, TR("Z telefonu", "From phone"), s.phoneLast.empty() ? "–" : s.phoneLast);
    c.text(494, y, "I2C:", font_s, BLACK);
    c.text(944, y, trunc(s.i2cDevices, font_s, 390), font_s, BLACK, RIGHT);
    y += 31;
    for (size_t i = 0; i < s.loadErrors.size() && i < 3 && y < H - 12; i++) {
        c.text(494, y, trunc(s.loadErrors[i], font_s, 440), font_s, BLACK);
        y += 26;
    }
}

// ------------------------------------------------------------------ public
void drawScreen(Canvas& c, ScreenId s, const UiContext& u) {
    c.clear(WHITE);
    switch (s) {
        case SCR_FLIGHT: drawFlight(c, u); break;
        case SCR_MAP: drawMap(c, u); break;
        case SCR_TOPO: drawTopo(c, u); break;
        case SCR_TRAFFIC: drawTraffic(c, u); break;
        case SCR_NAV: drawNav(c, u); break;
        case SCR_THERMAL: drawThermal(c, u); break;
        case SCR_AIRSPACE: drawAirspace(c, u); break;
        case SCR_FUEL: drawFuel(c, u); break;
        case SCR_SYSTEM: drawSystem(c, u); break;
        default: break;
    }
    drawStatusBar(c, s, u);
}

static constexpr int kAbY = 172, kAbH = 84;  // "inside airspace" alert buttons

AlertButton alertButtonAt(int id, int x, int y) {
    if (id != nav::AL_AIRSPACE_IN || y < kAbY - 6 || y > kAbY + kAbH + 10) return AB_NONE;
    return x < W / 2 ? AB_ESCAPE : AB_IGNORE;
}

void drawAlertBanner(Canvas& c, const UiContext& u, int id) {
    if (!u.alerts || id < 0) return;
    const nav::Alert& a = u.alerts->get(id);
    bool asp = id == nav::AL_AIRSPACE_IN;  // with the two buttons below
    PenScope red(id == nav::AL_CIRCLE_HINT ? COL_NONE : COL_RED);  // a hint is not a warning
    int h = asp ? 226 : 120;
    // black card with a white inner ring, on a white margin so it stands out from the screen below
    c.fillRect(0, 40, W, h + 8, WHITE);
    c.fillRoundRect(4, 44, W - 8, h, kCardR + 6, BLACK);
    c.roundRect(10, 50, W - 20, h - 12, kCardR + 2, WHITE, 2);
    c.text(30, 100, trunc(a.title, font_l, asp ? 900 : 760), font_l, WHITE);
    c.text(30, 140, trunc(a.detail, font_sb, asp ? 900 : 760), font_sb, WHITE);
    if (!asp) {
        c.text(W - 30, 92, TR("KLAWISZ", "KEY"), font_sb, WHITE, RIGHT);
        c.text(W - 30, 130, id == nav::AL_CIRCLE_HINT ? TR("= nie teraz", "= not now") : TR("= potwierdź", "= acknowledge"), font_sb,
               WHITE, RIGHT);
        return;
    }
    // [ LEAD ME OUT ]  [ IGNORE ]
    c.fillRoundRect(22, kAbY, W / 2 - 32, kAbH, 20, WHITE);
    c.text(22 + (W / 2 - 32) / 2, kAbY + 42, TR("WYPROWADŹ ZE STREFY", "LEAD ME OUT"), font_m, BLACK, CENTER);
    c.text(22 + (W / 2 - 32) / 2, kAbY + 72, TR("KLAWISZ", "KEY"), font_s, BLACK, CENTER);
    c.roundRect(W / 2 + 10, kAbY, W / 2 - 32, kAbH, 20, WHITE, 3);
    c.text(W / 2 + 10 + (W / 2 - 32) / 2, kAbY + 42, TR("IGNORUJ", "IGNORE"), font_m, WHITE, CENTER);
    c.text(W / 2 + 10 + (W / 2 - 32) / 2, kAbY + 72, TR("BOOT  ·  przypomni za 2 min", "BOOT  ·  reminds in 2 min"), font_s, WHITE, CENTER);
}

// ------------------------------------------------------------------ "LANDED?" question
// Same layout as the "inside airspace" alert: black card at the top, two buttons, the flight screen below.
static constexpr int kLaY = 176, kLaH = 84;

int landingAskButtonAt(int x, int y) {
    if (y < kLaY - 6 || y > kLaY + kLaH + 10) return -1;
    return x < W / 2 ? 0 : 1;
}

void drawLandingAsk(Canvas& c, const UiContext& u) {
    if (!u.nav) return;
    const NavState& n = *u.nav;
    const int h = 276;
    c.fillRect(0, 40, W, h + 8, WHITE);
    c.fillRoundRect(4, 44, W - 8, h, kCardR + 6, BLACK);
    c.roundRect(10, 50, W - 20, h - 12, kCardR + 2, WHITE, 2);
    c.text(30, 100, TR("LĄDOWANIE?", "LANDED?"), font_l, WHITE);
    // what the device sees: time without movement, ground speed, vario, height above the ground
    char b[160], v[24], a[48] = "";
    std::snprintf(v, sizeof v, "%+.1f", (double)n.vario1s);
    if (!std::isnan(n.aglTerrain)) std::snprintf(a, sizeof a, TR("  ·  %d m nad terenem", "  ·  %d m AGL"), (int)std::lround(n.aglTerrain));
    else if (!std::isnan(n.aglTakeoff)) std::snprintf(a, sizeof a, TR("  ·  %+d m od startu", "  ·  %+d m from takeoff"), (int)std::lround(n.aglTakeoff));
    std::snprintf(b, sizeof b, TR("brak ruchu od %s  ·  %d km/h  ·  vario %s%s", "no movement for %s  ·  %d km/h  ·  vario %s%s"),
                  fmtDur((float)n.landingStillS, false).c_str(), (int)std::lround(n.gsKmh), v, a);
    c.text(30, 140, trunc(b, font_sb, 900), font_sb, WHITE);
    // [ STILL FLYING ] (default, KEY)   [ LANDED ] (BOOT)
    c.fillRoundRect(22, kLaY, W / 2 - 32, kLaH, 20, WHITE);
    c.text(22 + (W / 2 - 32) / 2, kLaY + 42, TR("NADAL LECĘ", "STILL FLYING"), font_m, BLACK, CENTER);
    c.text(22 + (W / 2 - 32) / 2, kLaY + 72, TR("KLAWISZ  ·  nie pytaj przez 5 min", "KEY  ·  don't ask for 5 min"), font_s, BLACK, CENTER);
    c.roundRect(W / 2 + 10, kLaY, W / 2 - 32, kLaH, 20, WHITE, 3);
    c.text(W / 2 + 10 + (W / 2 - 32) / 2, kLaY + 42, TR("WYLĄDOWAŁEM", "LANDED"), font_m, WHITE, CENTER);
    c.text(W / 2 + 10 + (W / 2 - 32) / 2, kLaY + 72, TR("BOOT  ·  zakończ lot", "BOOT  ·  end the flight"), font_s, WHITE, CENTER);
    std::snprintf(b, sizeof b, TR("Bez odpowiedzi lot trwa dalej  ·  dalszy bezruch: koniec za %s",
                                  "No answer: the flight goes on  ·  still not moving: ends in %s"),
                  fmtDur((float)n.landingEndInS, false).c_str());
    c.text(W / 2, kLaY + kLaH + 30, b, font_s, WHITE, CENTER);
}

// ------------------------------------------------------------------ AIRSPACE EXIT ("lead me out")
static std::string fmtMinSec(float s) { return fmtDur(std::max(0.f, s), false); }

void drawEscape(Canvas& c, const UiContext& u) {
    const NavState& n = *u.nav;
    c.clear(WHITE);
    drawStatusBar(c, SCR_NAV, u, TR("WYJŚCIE", "EXIT"));
    card(c, 4, 44, 476, H - 5);
    card(c, 482, 44, W - 5, 197);
    card(c, 482, 203, W - 5, H - 5);
    const nav::EscapeResult* e = u.escape;
    if (!e || !e->inside) {
        c.text(240, 260, TR("✓ POZA STREFĄ", "✓ OUTSIDE"), font_l, BLACK, CENTER);
        c.text(240, 310, TR("powrót do nawigacji za chwilę", "back to navigation shortly"), font_sb, BLACK, CENTER);
        c.text(718, 120, TR("Strefa opuszczona", "Airspace left"), font_m, BLACK, CENTER);
        c.text(718, 520, TR("przytrzymaj KLAWISZ: zamknij", "hold KEY: close"), font_s, BLACK, CENTER);
        return;
    }
    // ---- zone
    const nav::Airspace* z = (u.asp && !e->zones.empty() && e->zones[0] >= 0 && e->zones[0] < (int)u.asp->zones().size()) ? &u.asp->zones()[e->zones[0]] : nullptr;
    label(c, 494, 68, TR("JESTEŚ W STREFIE", "YOU ARE INSIDE"));
    if (z) {
        c.text(494, 108, trunc(z->name, font_m, W - 494 - 18), font_m, BLACK);
        std::string lim = z->cls + "  " + z->lower.label() + " – " + z->upper.label();
        c.text(494, 142, trunc(lim, font_sb, W - 494 - 18), font_sb, BLACK);
    }
    if (e->zones.size() > 1) {
        char b[48];
        std::snprintf(b, sizeof b, TR("+ %d inne strefy w tym miejscu", "+ %d more zones here"), (int)e->zones.size() - 1);
        c.text(494, 178, b, font_s, BLACK);
    }
    // ---- best way out: big indicator on the left
    const nav::EscapeOption& o = e->best;
    char b[64];
    if (!o.valid) {
        c.text(240, 250, TR("Brak drogi wyjścia", "No way out found"), font_m, BLACK, CENTER);
        c.text(240, 290, TR("w promieniu 30 km", "within 30 km"), font_sb, BLACK, CENTER);
    } else if (o.kind == nav::EscapeOption::Horizontal) {
        const int cx = 240, cy = 262, R = 170;
        c.circle(cx, cy, R, BLACK, 3);
        Pt tri[3] = {{cx - 14, cy - R - 14}, {cx + 14, cy - R - 14}, {cx, cy - R + 8}};
        c.fillPolygon(tri, 3, BLACK);  // our track
        float rel = n.fix ? (float)nav::wrap180(o.bearingDeg - n.trackDeg) : 0.f;
        c.arrow(cx, cy, 250, rel, BLACK);
        if (std::fabs(rel) < 10) std::snprintf(b, sizeof b, "%s", TR("PROSTO", "STRAIGHT ON"));
        else std::snprintf(b, sizeof b, rel < 0 ? TR("W LEWO %d°", "LEFT %d°") : TR("W PRAWO %d°", "RIGHT %d°"), (int)std::lround(std::fabs(rel)));
        c.text(240, 500, b, font_l, BLACK, CENTER);
    } else {
        bool up = o.kind == nav::EscapeOption::Up;
        // big vertical arrow
        int cx = 240, top = 70, bot = 410;
        int base = up ? top + 130 : bot - 130, tip = up ? top : bot;
        Pt head[3] = {{cx - 110, base}, {cx + 110, base}, {cx, tip}};
        c.fillPolygon(head, 3, BLACK);
        if (up) c.fillRect(cx - 40, top + 128, 80, bot - top - 128, BLACK);
        else c.fillRect(cx - 40, top, 80, bot - top - 128, BLACK);
        c.text(240, 480, up ? TR("WZNOŚ SIĘ", "CLIMB") : TR("ZNIŻAJ SIĘ", "DESCEND"), font_l, BLACK, CENTER);
        std::snprintf(b, sizeof b, TR("do %d m  (%+d m)", "to %d m  (%+d m)"), (int)std::lround(o.targetAlt), (int)std::lround(o.dAltM));
        c.text(240, 520, b, font_sb, BLACK, CENTER);
    }
    // ---- numbers + the alternatives
    int y = 238;
    label(c, 494, y, TR("NAJSZYBCIEJ", "FASTEST"));
    y += 46;
    if (o.valid && o.kind == nav::EscapeOption::Horizontal) {
        std::snprintf(b, sizeof b, TR("kurs %03d°", "course %03d°"), (int)std::lround(o.bearingDeg) % 360);
        c.text(494, y, b, font_m, BLACK);
        c.text(W - 18, y, fmtDistKm(o.distM) + " km", font_m, BLACK, RIGHT);
    } else if (o.valid) {
        std::snprintf(b, sizeof b, "%+d m", (int)std::lround(o.dAltM));
        c.text(494, y, b, font_m, BLACK);
        std::snprintf(b, sizeof b, "%.1f m/s", (double)(o.kind == nav::EscapeOption::Up ? u.set->escClimbMs : u.set->escSinkMs));
        c.text(W - 18, y, b, font_m, BLACK, RIGHT);
    }
    if (o.valid) {
        y += 40;
        c.text(494, y, TR("czas ok.", "time approx."), font_sb, BLACK);
        c.text(W - 18, y, fmtMinSec(o.timeS), font_m, BLACK, RIGHT);
    }
    y += 22;
    c.hline(494, y, W - 494 - 16, BLACK);
    y += 34;
    auto alt = [&](const nav::EscapeOption& x, const char* name, const std::string& what) {
        bool best = o.valid && x.valid && x.kind == o.kind;
        c.text(494, y, std::string(best ? "► " : "   ") + name, font_sb, BLACK);
        std::string no = TR("niemożliwe", "not possible");
        if (x.overLimit && u.set && u.set->maxFl > 0) {
            char lb[40];
            std::snprintf(lb, sizeof lb, TR("ponad FL%d", "above FL%d"), u.set->maxFl);
            no = lb;
        }
        c.text(W - 18, y, x.valid ? what + "  " + fmtMinSec(x.timeS) : no, font_sb, BLACK, RIGHT);
        y += 34;
    };
    alt(e->horiz, TR("w poziomie", "level"), fmtDistKm(e->horiz.distM) + " km");
    std::snprintf(b, sizeof b, "%+d m", (int)std::lround(e->up.dAltM));
    alt(e->up, TR("w górę", "up"), b);
    std::snprintf(b, sizeof b, "%+d m", (int)std::lround(e->down.dAltM));
    alt(e->down, TR("w dół", "down"), b);
    c.text(718, 522, TR("przytrzymaj KLAWISZ: zamknij", "hold KEY: close"), font_s, BLACK, CENTER);
}

// ------------------------------------------------------------------ route check
void drawRouteCheck(Canvas& c, const UiContext& u, const std::string& routeName, const std::vector<nav::RouteConflict>& list) {
    c.clear(WHITE);
    drawStatusBar(c, SCR_NAV, u, TR("TRASA", "ROUTE"));
    int nConf = 0;
    for (auto& r : list) nConf += r.conflict;
    char b[120];
    std::string flTxt;
    if (u.set->maxFl > 0) {
        char t[24];
        std::snprintf(t, sizeof t, TR(" i FL%d", " and FL%d"), u.set->maxFl);
        flTxt = t;
    }
    if (nConf) {
        c.fillRoundRect(4, 44, W - 8, 92, kCardR + 6, BLACK);
        std::snprintf(b, sizeof b, TR("TRASA PRZECINA STREFY: %d", "ROUTE CROSSES AIRSPACE: %d"), nConf);
        c.text(W / 2, 88, b, font_l, WHITE, CENTER);
        std::snprintf(b, sizeof b, TR("poniżej %d m nad terenem%s – sprawdź przed lotem", "below %d m AGL%s – check before the flight"), (int)u.set->routeCheckAglM,
                      flTxt.c_str());
        c.text(W / 2, 122, b, font_sb, WHITE, CENTER);
    } else {
        card(c, 4, 44, W - 5, 135);
        c.text(W / 2, 88, TR("✓ Trasa nie przecina stref", "✓ Route clear of airspace"), font_l, BLACK, CENTER);
        std::snprintf(b, sizeof b, TR("poniżej %d m nad terenem%s", "below %d m AGL%s"), (int)u.set->routeCheckAglM, flTxt.c_str());
        c.text(W / 2, 122, b, font_sb, BLACK, CENTER);
    }
    card(c, 4, 142, W - 5, H - 5);
    c.text(16, 170, trunc(routeName, font_sb, 600), font_sb, BLACK);
    label(c, 944, 170, TR("km od startu trasy", "km from route start"), RIGHT);
    c.hline(10, 180, W - 20, BLACK);
    int y = 214;
    size_t shown = 0;
    for (auto& r : list) {
        if (y > 470) break;
        if (!u.asp || r.zone < 0 || r.zone >= (int)u.asp->zones().size()) continue;
        const nav::Airspace& z = u.asp->zones()[r.zone];
        if (r.conflict) c.fillRoundRect(12, y - 25, 30, 32, 8, BLACK);
        c.text(27, y, r.conflict ? "!" : "–", font_sb, r.conflict ? WHITE : BLACK, CENTER);
        c.text(52, y, trunc(z.name, font_sb, 340), font_sb, BLACK);
        c.text(400, y, trunc(z.cls + "  " + z.lower.label() + " – " + z.upper.label(), font_s, 290), font_s, BLACK);
        const char* act = r.act == nav::Activation::Inactive ? TR("nieaktywna", "inactive")
                          : r.act == nav::Activation::Unknown ? TR("wg planu?", "schedule?")
                          : r.conflict ? "" : TR("wysoko", "high");
        c.text(800, y, act, font_s, BLACK, RIGHT);
        std::snprintf(b, sizeof b, "%.1f", (double)r.atKm);
        c.text(944, y, b, font_sb, BLACK, RIGHT);
        y += 40;
        shown++;
    }
    if (list.size() > shown) {
        std::snprintf(b, sizeof b, TR("… i %d więcej", "… and %d more"), (int)(list.size() - shown));
        c.text(52, y, b, font_s, BLACK);
    }
    c.text(W / 2, 522, TR("Dotknij ekranu lub naciśnij przycisk, aby zamknąć", "Tap the screen or press a key to close"), font_s, BLACK, CENTER);
}

// tank question geometry (right card of the summary)
static constexpr int kSqX = 486, kSqW = W - 10 - kSqX;  // card
static constexpr int kSqBY = 318, kSqBH = 64;            // -1 / -0.1 / +0.1 / +1
static constexpr int kSqKY = 398, kSqKH = 86;            // SKIP / SAVE

SummaryButton summaryButtonAt(int x, int y) {
    if (x < kSqX + 10 || x > kSqX + kSqW - 10) return SB_NONE;
    if (y >= kSqBY && y < kSqBY + kSqBH) {
        int i = (x - kSqX - 10) * 4 / (kSqW - 20);
        return (SummaryButton)(SB_M1 + std::max(0, std::min(3, i)));
    }
    if (y >= kSqKY && y < kSqKY + kSqKH) return x < kSqX + kSqW / 2 ? SB_SKIP : SB_SAVE;
    return SB_NONE;
}

void drawSummary(Canvas& c, const UiContext& u, const FuelAsk* ask) {
    const auto& f = u.fc->lastFlight;
    c.clear(WHITE);
    drawStatusBar(c, SCR_FLIGHT, u, TR("PODSUMOWANIE", "SUMMARY"));
    char b[64];
    const bool q = ask && ask->active;
    // stats: whole width, or the left card next to the tank question
    const int x0 = q ? 10 : 100, x1 = q ? kSqX - 8 : W - 101;
    c.text(q ? (x0 + x1) / 2 : W / 2, q ? 88 : 100, TR("LOT ZAKOŃCZONY", "FLIGHT COMPLETED"), q ? font_m : font_l, BLACK, CENTER);
    card(c, x0, q ? 110 : 130, x1, q ? H - 10 : 446);
    int y = q ? 156 : 180;
    auto row = [&](const char* l, const std::string& v) {
        const Font& vf = q ? font_sb : font_m;
        int vw = Canvas::textWidth(v.c_str(), vf);
        const int lx = q ? x0 + 22 : 130, vx = q ? x1 - 20 : 830;
        c.text(lx, y, trunc(l, q ? font_s : font_sb, vx - lx - vw - 16), q ? font_s : font_sb, BLACK);
        c.text(vx, y, v, vf, BLACK, RIGHT);
        y += q ? 50 : 46;
    };
    row(TR("Czas lotu", "Flight time"), fmtDur((float)f.durationS));
    std::snprintf(b, sizeof b, "%d m", (int)std::lround(f.maxAlt));
    row(TR("Maks. wysokość", "Max altitude"), b);
    std::snprintf(b, sizeof b, "%+.1f / %+.1f m/s", (double)f.maxClimb, (double)f.maxSink);
    row(q ? TR("Wznosz. / opad. maks.", "Max climb / sink") : TR("Maks. wznoszenie / opadanie", "Max climb / sink"), b);
    std::snprintf(b, sizeof b, "%.1f km", (double)f.distKm);
    row(TR("Przebyta trasa", "Distance flown"), b);
    std::snprintf(b, sizeof b, "%.1f km", (double)f.maxDistHomeKm);
    row(q ? TR("Maks. od startu", "Max from takeoff") : TR("Maks. odległość od startu", "Max distance from takeoff"), b);
    std::snprintf(b, sizeof b, "%.1f l", (double)f.fuelUsedL);
    row(TR("Zużyte paliwo (szac.)", "Fuel used (est.)"), b);
    if (!q) {
        if (u.sys && !u.sys->logFile.empty()) c.text(W / 2, 486, u.sys->logFile, font_s, BLACK, CENTER);
        c.text(W / 2, 524, TR("Naciśnij klawisz, aby wrócić", "Press a key to return"), font_s, BLACK, CENTER);
        return;
    }
    if (u.sys && !u.sys->logFile.empty()) {
        std::string lf = u.sys->logFile.substr(u.sys->logFile.find_last_of('/') + 1);
        c.text(x0 + 22, H - 26, trunc(lf, font_s, x1 - x0 - 44), font_s, BLACK);
    }
    // ---- tank question
    c.fillRoundRect(kSqX, 50, kSqW, H - 60, kCardR + 4, BLACK);
    const int cx = kSqX + kSqW / 2;
    c.text(cx, 96, TR("ILE ZOSTAŁO W BAKU?", "FUEL LEFT IN THE TANK?"), font_m, WHITE, CENTER);
    std::snprintf(b, sizeof b, "%.1f", (double)ask->value);
    int vw = Canvas::textWidth(b, font_xl);
    c.text(cx - 20, 204, b, font_xl, WHITE, CENTER);
    c.text(cx - 20 + vw / 2 + 10, 204, "l", font_l, WHITE);
    std::snprintf(b, sizeof b, TR("szacunek %.1f l  ·  na starcie %.1f l", "estimate %.1f l  ·  at takeoff %.1f l"), (double)ask->est,
                  (double)ask->startL);
    c.text(cx, 250, trunc(b, font_s, kSqW - 30), font_s, WHITE, CENTER);
    // used / rate preview
    float used = ask->startL - ask->value, h = f.durationS / 3600.f;
    if (h > 0.05f && used > 0) std::snprintf(b, sizeof b, TR("zużyto %.1f l  =  %.1f l/h", "used %.1f l  =  %.1f l/h"), (double)used, (double)(used / h));
    else std::snprintf(b, sizeof b, "%s", TR("odczytaj poziom ze skali zbiornika", "read the level on the tank scale"));
    c.text(cx, 290, trunc(b, font_sb, kSqW - 30), font_sb, WHITE, CENTER);
    static const char* steps[4] = {"–1", "–0.1", "+0.1", "+1"};
    const int bw = (kSqW - 20) / 4;
    for (int i = 0; i < 4; i++) {
        int x = kSqX + 10 + i * bw;
        c.fillRoundRect(x + 4, kSqBY, bw - 8, kSqBH, 14, WHITE);
        c.text(x + bw / 2, kSqBY + 44, steps[i], font_m, BLACK, CENTER);
    }
    const int hw = (kSqW - 20) / 2;
    c.roundRect(kSqX + 14, kSqKY, hw - 8, kSqKH, 18, WHITE, 3);
    c.text(kSqX + 14 + (hw - 8) / 2, kSqKY + 44, TR("POMIŃ", "SKIP"), font_m, WHITE, CENTER);
    c.text(kSqX + 14 + (hw - 8) / 2, kSqKY + 74, TR("BOOT długo", "BOOT long"), font_s, WHITE, CENTER);
    c.fillRoundRect(kSqX + 10 + hw + 4, kSqKY, hw - 8, kSqKH, 18, WHITE);
    c.text(kSqX + 10 + hw + 4 + (hw - 8) / 2, kSqKY + 44, TR("ZAPISZ", "SAVE"), font_m, BLACK, CENTER);
    c.text(kSqX + 10 + hw + 4 + (hw - 8) / 2, kSqKY + 74, TR("KLAWISZ długo", "KEY long"), font_s, BLACK, CENTER);
    c.text(cx, H - 22, TR("KLAWISZ +0.1 l  ·  BOOT –0.1 l", "KEY +0.1 l  ·  BOOT –0.1 l"), font_s, WHITE, CENTER);
}

// ------------------------------------------------------------------ yes / no card
static constexpr int kYnY = 120, kYnH = 300;

int yesNoButtonAt(int x, int y) {
    if (y < kYnY + kYnH - 100 || y >= kYnY + kYnH) return -1;
    return x >= W / 2 ? 1 : 0;
}

void drawYesNo(Canvas& c, const UiContext& u, const std::string& title, const std::string& line1, const std::string& line2,
               const char* no, const char* yes) {
    c.clear(WHITE);
    drawStatusBar(c, SCR_FUEL, u, TR("PALIWO", "FUEL"));
    const int x0 = 80, w = W - 160;
    c.fillRoundRect(x0, kYnY, w, kYnH, kCardR + 4, BLACK);
    c.text(W / 2, kYnY + 60, trunc(title, font_l, w - 40), font_l, WHITE, CENTER);
    c.text(W / 2, kYnY + 112, trunc(line1, font_m, w - 40), font_m, WHITE, CENTER);
    c.text(W / 2, kYnY + 150, trunc(line2, font_s, w - 40), font_s, WHITE, CENTER);
    const int by = kYnY + kYnH - 92, hw = w / 2 - 30;
    c.roundRect(x0 + 20, by, hw, 72, 18, WHITE, 3);
    c.text(x0 + 20 + hw / 2, by + 38, no, font_m, WHITE, CENTER);
    c.text(x0 + 20 + hw / 2, by + 64, TR("KLAWISZ", "KEY"), font_s, WHITE, CENTER);
    c.fillRoundRect(W / 2 + 10, by, hw, 72, 18, WHITE);
    c.text(W / 2 + 10 + hw / 2, by + 38, yes, font_m, BLACK, CENTER);
    c.text(W / 2 + 10 + hw / 2, by + 64, "BOOT", font_s, BLACK, CENTER);
}

void drawTransferBanner(Canvas& c, const UiContext& u) {
    if (!u.sys || u.sys->phoneState != 3) return;
    const int y = H - 70;
    c.fillRect(0, y - 4, W, 74, WHITE);
    c.fillRoundRect(4, y, W - 8, 66, kCardR, WHITE);
    c.roundRect(4, y, W - 8, 66, kCardR, BLACK, 3);
    char b[32];
    std::snprintf(b, sizeof b, "%d%%", (int)std::lround(u.sys->phoneProgress * 100));
    c.text(16, y + 30, TR("Odbieranie z telefonu:", "Receiving from phone:"), font_sb, BLACK);
    c.text(W - 16, y + 30, b, font_sb, BLACK, RIGHT);
    c.text(16 + Canvas::textWidth(TR("Odbieranie z telefonu: ", "Receiving from phone: "), font_sb), y + 30, trunc(u.sys->phoneFile, font_sb, 560),
           font_sb, BLACK);
    c.roundRect(16, y + 40, W - 32, 18, 9, BLACK, 2);
    c.fillRoundRect(19, y + 43, (int)((W - 38) * std::max(0.f, std::min(1.f, u.sys->phoneProgress))), 12, 6, BLACK);
}

void drawPowerHint(Canvas& c) {
    const int x = 180, y = 190, w = 600, h = 160;
    c.fillRoundRect(x, y, w, h, 24, WHITE);
    c.roundRect(x, y, w, h, 24, BLACK, 6);
    c.text(W / 2, y + 70, TR("WYŁĄCZANIE…", "POWERING OFF…"), font_l, BLACK, CENTER);
    c.text(W / 2, y + 115, TR("trzymaj oba przyciski jeszcze 2 s", "keep holding both buttons for 2 s"), font_sb, BLACK, CENTER);
    c.text(W / 2, y + 145, TR("puść, aby anulować", "release to cancel"), font_s, BLACK, CENTER);
}

void drawPowerOff(Canvas& c, const char* line1, const char* line2, nav::TopoMap* topo, double lat, double lon) {
    c.clear(WHITE);
    bool map = false;
    if (topo && !topo->areas().empty()) {
        // decorative background: the map around the last position (or the first map area)
        if (std::isnan(lat) || std::isnan(lon) || topo->areaFor(lat, lon) < 0) {
            lat = topo->areas()[0].lat0;
            lon = topo->areas()[0].lon0;
        }
        int z = nearestMapZoom(topo, 11);  // z11: towns, main roads, water - calm enough for a background
        double px, py;
        nav::topoToPixel(lat, lon, z, px, py);
        map = drawTilesRect(c, topo, z, std::floor(px) - W / 2, std::floor(py) - H / 2, 0, 0, W, H) > 0;
    }
    if (map) {
        const int bw = 640, bh = 260, bx = (W - bw) / 2, by = 118;
        c.fillRoundRect(bx - 8, by - 8, bw + 16, bh + 16, kCardR + 8, WHITE);
        c.roundRect(bx, by, bw, bh, kCardR + 4, BLACK, 3);
        const char* osm = TR("mapa: OpenStreetMap", "map: OpenStreetMap");
        int tw = Canvas::textWidth(osm, font_s);
        c.fillRect(W - tw - 20, H - 34, tw + 20, 34, WHITE);
        c.text(W - 10, H - 10, osm, font_s, BLACK, RIGHT);
    }
    c.text(W / 2, 200, "ParaNav", font_xl, BLACK, CENTER);
    c.text(W / 2, 290, line1, font_l, BLACK, CENTER);
    c.text(W / 2, 345, line2, font_sb, BLACK, CENTER);
}

// ------------------------------------------------------------------ SAVED FLIGHT VIEWER
namespace {
constexpr int FPW = 300;                        // data panel on the left
constexpr int FMX = FPW, FMY = 40, FMW = W - FPW, FMH = 362;  // map
constexpr int FGY = FMY + FMH, FGH = H - FGY;   // profile (graph + readout line)
constexpr int FGT = FGY + 6, FGB = H - 40;      // graph top / bottom
constexpr int FBW = 70, FBH = 56;               // map buttons (right edge)
constexpr int FBX = W - FBW - 8;
constexpr int FBY[3] = {FMY + 8, FMY + 8 + FBH + 8, FMY + 8 + 2 * (FBH + 8)};
constexpr int FKY = H - 64, FKH = 56;           // panel buttons: DELETE / CLOSE
constexpr int FTY = 92, FTH = 40;               // panel tabs: FLIGHT / ANALYSIS
constexpr int FDY = 150, FDH = 240;             // delete confirmation card
constexpr int kFvMinZ = 5, kFvMaxZ = 14;

int fvLocal(const UiContext& u, int utcSec) {
    int t = utcSec + (u.set ? u.set->tzOffsetMin * 60 : 0);
    return ((t % 86400) + 86400) % 86400;
}
std::string fvClock(int sec) {
    char b[16];
    sec = ((sec % 86400) + 86400) % 86400;
    std::snprintf(b, sizeof b, "%02d:%02d", sec / 3600, (sec / 60) % 60);
    return b;
}
// profile x for time t
int fvTx(const nav::FlightLog& l, int t) {
    int d = std::max(1, l.st.durationS);
    return FMX + 8 + (int)((int64_t)t * (FMW - 16) / d);
}
// vario and ground speed around point i (+-10 s)
void fvRates(const nav::FlightLog& l, int i, float& vario, float& kmh) {
    int a = i, b = i;
    while (a > 0 && l.pts[i].t - l.pts[a].t < 10) a--;
    while (b + 1 < (int)l.pts.size() && l.pts[b].t - l.pts[i].t < 10) b++;
    int dt = l.pts[b].t - l.pts[a].t;
    vario = kmh = NAN;
    if (dt <= 0) return;
    vario = (float)(l.pts[b].alt - l.pts[a].alt) / dt;
    kmh = (float)(nav::distanceM({l.pts[a].lat, l.pts[a].lon}, {l.pts[b].lat, l.pts[b].lon}) / dt * 3.6);
}
}  // namespace

void flightViewSetMaps(FlightView& v, nav::TopoMap* topo) {
    v.mapUnder = false;
    v.zMin = kFvMinZ;
    v.zMax = kFvMaxZ;
    if (!v.log || v.log->pts.empty() || !topo) return;
    const nav::FlightLog& l = *v.log;
    int lo = 99, hi = -1;
    for (const auto& a : topo->areas()) {
        // map area overlapping the flight's box
        if (a.latS > l.maxLat || a.latN < l.minLat || a.lonW > l.maxLon || a.lonE < l.minLon) continue;
        for (int z = nav::kTopoMinZoom; z <= nav::kTopoMaxZoom; z++)
            if (a.hasZoom(z)) lo = std::min(lo, z), hi = std::max(hi, z);
    }
    if (hi < 0) return;  // no map under this flight: free zoom over a white background
    v.mapUnder = true;
    v.zMin = std::max(kFvMinZ, lo - 1);  // one level below the map: half-size tiles
    v.zMax = hi;
}

void flightViewFit(FlightView& v) {
    if (!v.log || v.log->pts.empty()) return;
    const nav::FlightLog& l = *v.log;
    for (int z = v.zMax; z >= kFvMinZ; z--) {
        double x0, y0, x1, y1;
        nav::topoToPixel(l.maxLat, l.minLon, z, x0, y0);
        nav::topoToPixel(l.minLat, l.maxLon, z, x1, y1);
        if ((x1 - x0 <= FMW - 2 * FBW - 40 && y1 - y0 <= FMH - 60) || z == kFvMinZ) {
            v.z = z;
            v.cx = (x0 + x1) / 2;
            v.cy = (y0 + y1) / 2;
            v.zFloor = std::min(v.zMin, z);  // a long flight: whole flight even below the map levels
            v.mapMoved = true;
            return;
        }
    }
}

bool flightViewZoom(FlightView& v, int dir) {
    int nz = std::max(std::min(v.zFloor, v.zMin), std::min(v.zMax, v.z + (dir > 0 ? 1 : -1)));
    if (nz == v.z) return false;
    double k = std::ldexp(1.0, nz - v.z);
    v.cx *= k;
    v.cy *= k;
    v.z = nz;
    v.mapMoved = true;
    return true;
}

bool flightViewPan(FlightView& v, int x, int y, int dx, int dy) {
    if (x < FMX || x >= FMX + FMW || y < FMY || y >= FMY + FMH) return false;
    v.cx -= dx;
    v.cy -= dy;
    v.mapMoved = true;
    return true;
}

FlightViewAction flightViewTap(FlightView& v, int x, int y) {
    if (!v.log) return FV_NONE;
    if (v.askDelete) {  // [ CANCEL ] [ DELETE ]
        if (y >= FDY + FDH - 90 && y < FDY + FDH) {
            v.askDelete = false;
            return x >= W / 2 ? FV_DELETE : FV_REDRAW;
        }
        return FV_NONE;
    }
    if (x < FPW) {
        if (y >= FTY - 6 && y < FTY + FTH + 6) {  // tabs
            bool an = x >= FPW / 2;
            if (an == v.showAnalysis) return FV_NONE;
            v.showAnalysis = an;
            return FV_REDRAW;
        }
        if (y >= FKY && y < FKY + FKH) {
            if (x < FPW / 2) {
                v.askDelete = true;
                return FV_REDRAW;
            }
            return FV_CLOSE;
        }
        return FV_NONE;
    }
    if (x >= FBX && y >= FBY[0] && y < FBY[2] + FBH) {
        if (y < FBY[0] + FBH) return flightViewZoom(v, +1) ? FV_REDRAW : FV_NONE;
        if (y >= FBY[1] && y < FBY[1] + FBH) return flightViewZoom(v, -1) ? FV_REDRAW : FV_NONE;
        if (y >= FBY[2]) {
            flightViewFit(v);
            return FV_REDRAW;
        }
        return FV_NONE;
    }
    if (y >= FMY && y < FMY + FMH) {  // map: this point to the centre
        v.cx += x - (FMX + FMW / 2);
        v.cy += y - (FMY + FMH / 2);
        v.mapMoved = true;
        return FV_REDRAW;
    }
    if (y >= FGY && !v.log->pts.empty()) {  // profile: select the point at this time
        const nav::FlightLog& l = *v.log;
        int best = 0, bd = 1 << 30;
        for (int i = 0; i < (int)l.pts.size(); i++) {
            int d = std::abs(fvTx(l, l.pts[i].t) - x);
            if (d < bd) bd = d, best = i;
        }
        v.cursor = best;
        return FV_REDRAW;
    }
    return FV_NONE;
}

void drawFlightView(Canvas& c, const UiContext& u, const FlightView& v) {
    c.clear(WHITE);
    if (!v.log || v.log->pts.empty()) return;
    const nav::FlightLog& l = *v.log;
    const nav::FlightStats& st = l.st;
    char b[96];

    // ---- map (drawn first, the panels are drawn over its edges)
    const double ox = std::floor(v.cx) - FMW / 2, oy = std::floor(v.cy) - FMH / 2;
    auto to = [&](double la, double lo) {
        double px, py;
        nav::topoToPixel(la, lo, v.z, px, py);
        double xx = std::max(-30000.0, std::min(30000.0, px - ox + FMX)), yy = std::max(-30000.0, std::min(30000.0, py - oy + FMY));
        return Pt{(int)std::lround(xx), (int)std::lround(yy)};
    };
    int tiles = drawTilesRect(c, u.topo, v.z, ox, oy, FMX, FMY, FMW, FMH);
    {
        static std::vector<Pt> tp;  // reused
        tp.clear();
        tp.reserve(l.pts.size());
        Pt last{-99999, -99999};
        for (const auto& p : l.pts) {
            Pt q = to(p.lat, p.lon);
            if (std::abs(q.x - last.x) + std::abs(q.y - last.y) < 2) continue;  // same pixel
            tp.push_back(q);
            last = q;
        }
        // track: double line, hollow inside (roads are solid black) with direction arrows every 60 px
        const int n = (int)tp.size();
        c.polyline(tp.data(), n, WHITE, 17);
        c.polyline(tp.data(), n, BLACK, 11);
        c.polyline(tp.data(), n, WHITE, 5);
        // arrows only when the track is big enough on the screen (zoomed out, a small flight would be
        // all arrows): the track's extent at least 200 px
        int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -(1 << 30), by1 = -(1 << 30);
        for (const Pt& q : tp) bx0 = std::min(bx0, q.x), bx1 = std::max(bx1, q.x), by0 = std::min(by0, q.y), by1 = std::max(by1, q.y);
        const bool arrows = n > 1 && std::max(bx1 - bx0, by1 - by0) >= 200;
        double acc = 0;
        for (int i = 1; i < n && arrows; i++) {
            acc += std::hypot(tp[i].x - tp[i - 1].x, tp[i].y - tp[i - 1].y);
            if (acc >= 60) {
                acc = 0;
                float ang = (float)(std::atan2(tp[i].x - tp[i - 1].x, -(tp[i].y - tp[i - 1].y)) * 180 / nav::kPi);
                c.arrow(tp[i].x, tp[i].y, 26, ang, BLACK);
            }
        }
    }
    Pt t0 = to(l.pts.front().lat, l.pts.front().lon), t1 = to(l.pts.back().lat, l.pts.back().lon);
    c.fillCircle(t0.x, t0.y, 13, WHITE);
    c.fillCircle(t0.x, t0.y, 9, BLACK);  // takeoff: dot
    c.fillRect(t1.x - 11, t1.y - 11, 22, 22, WHITE);
    c.rect(t1.x - 8, t1.y - 8, 16, 16, BLACK, 4);  // landing: square
    if (v.cursor >= 0 && v.cursor < (int)l.pts.size()) {
        Pt q = to(l.pts[v.cursor].lat, l.pts[v.cursor].lon);
        c.fillCircle(q.x, q.y, 16, WHITE);
        c.circle(q.x, q.y, 14, BLACK, 4);
        c.fillCircle(q.x, q.y, 4, BLACK);
    }
    if (tiles == 0) {
        // map under the flight, but not at this scale (a long flight shown whole) / no map here at all
        const char* nm = v.mapUnder && v.z < v.zMin ? TR("mapa niedostępna w tej skali", "no map at this scale")
                                                    : TR("brak mapy dla tego miejsca", "no map for this place");
        int tw = Canvas::textWidth(nm, font_s);
        c.fillRect(FMX + 8, FMY + 8, tw + 16, 30, WHITE);
        c.text(FMX + 16, FMY + 30, nm, font_s, BLACK);
    }
    // scale bar, bottom left of the map
    {
        double mpp = nav::topoMetresPerPixel((l.minLat + l.maxLat) / 2, v.z);
        if (!(mpp > 0.01)) mpp = 0.01;
        static const float steps[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000};
        float m = steps[0];
        for (float s : steps)
            if (s / mpp <= 150) m = s;
        int len = std::max(2, std::min(150, (int)std::lround(m / mpp)));
        if (m < 1000) std::snprintf(b, sizeof b, "%d m", (int)m);
        else std::snprintf(b, sizeof b, "%d km", (int)(m / 1000));
        int tw = Canvas::textWidth(b, font_s);
        int bx = FMX + 14, y = FMY + FMH - 14;
        c.fillRect(bx - 6, y - 30, len + tw + 26, 40, WHITE);
        c.fillRect(bx, y - 4, len, 6, BLACK);
        c.vline(bx, y - 12, 16, BLACK);
        c.vline(bx + len - 1, y - 12, 16, BLACK);
        c.text(bx + len + 10, y + 2, b, font_s, BLACK);
    }
    // zoom buttons; at the end of the zoom range: no shadow, dashed edge, faded sign
    const char* bl[3] = {"+", "–", TR("CAŁY", "ALL")};
    const bool off[3] = {v.z >= v.zMax, v.z <= std::min(v.zFloor, v.zMin), false};
    for (int i = 0; i < 3; i++) {
        if (!off[i]) c.fillRoundRect(FBX + 4, FBY[i] + 4, FBW, FBH, 12, BLACK);  // shadow
        c.fillRoundRect(FBX, FBY[i], FBW, FBH, 12, WHITE);
        if (off[i]) {
            c.rect(FBX + 2, FBY[i] + 2, FBW - 4, FBH - 4, BLACK, 1);
        } else {
            c.roundRect(FBX, FBY[i], FBW, FBH, 12, BLACK, 3);
        }
        c.text(FBX + FBW / 2, FBY[i] + (i < 2 ? 42 : 37), bl[i], i < 2 ? font_l : font_s, BLACK, CENTER);
        if (off[i])  // fade: every other pixel of the sign white
            for (int y = FBY[i] + 4; y < FBY[i] + FBH - 4; y++)
                for (int x = FBX + 4 + (y & 1); x < FBX + FBW - 4; x += 2) c.px(x, y, WHITE);
    }
    c.hline(FMX, FGY - 1, FMW, BLACK);
    c.hline(FMX, FGY, FMW, BLACK);

    // ---- altitude profile with the ground below (terrain files)
    c.fillRect(FMX, FGY + 1, FMW, FGH - 1, WHITE);
    {
        const int gx0 = FMX + 8, gx1 = W - 8, gw = gx1 - gx0;
        std::vector<int16_t> alt(gw, INT16_MIN), gnd(gw, INT16_MIN);
        size_t j = 0;
        const int gn = (int)l.ground.size();
        for (int x = 0; x < gw; x++) {
            int t = (int)((int64_t)x * std::max(1, st.durationS) / std::max(1, gw - 1));
            while (j + 1 < l.pts.size() && l.pts[j + 1].t <= t) j++;
            alt[x] = l.pts[j].alt;
            // terrain: precomputed by computeGround() (never read from the card while drawing)
            if (gn > 1) {
                int16_t g = l.ground[std::min(gn - 1, (int)((int64_t)x * (gn - 1) / std::max(1, gw - 1)))];
                if (g != nav::FlightLog::kNoGround) gnd[x] = g;
            }
        }
        float lo = st.minAlt, hi = st.maxAlt;
        for (int x = 0; x < gw; x++)
            if (gnd[x] != INT16_MIN) lo = std::min(lo, (float)gnd[x]);
        lo = std::floor(lo / 100) * 100;
        hi = std::max(lo + 100, std::ceil(hi / 100) * 100);
        auto ay = [&](float a) { return FGB - (int)std::lround((a - lo) / (hi - lo) * (FGB - FGT - 4)); };
        // ground: hatched, outlined
        for (int x = 0; x < gw; x++) {
            if (gnd[x] == INT16_MIN) continue;
            int gy = std::max(FGT, ay(gnd[x]));
            for (int y = gy; y <= FGB; y++)
                if (((gx0 + x) + y) % 6 == 0) c.px(gx0 + x, y, BLACK);
            c.px(gx0 + x, gy, BLACK);
        }
        // altitude grid: dotted lines every 100/200/500 m
        float stepA = 100;  // at most 4 grid lines
        for (float st2 : {100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f}) {
            stepA = st2;
            if ((hi - lo) / st2 <= 4) break;
        }
        for (float a = std::ceil(lo / stepA) * stepA; a <= hi; a += stepA) {
            int y = ay(a);
            if (y >= FGT + 14) c.line(gx0, y, gx1, y, BLACK, 1, 4);
        }
        // time ticks every 15 / 30 / 60 min (local time)
        int stepT = st.durationS <= 3600 ? 900 : st.durationS <= 3 * 3600 ? 1800 : 3600;
        int s0 = fvLocal(u, l.startSec);
        for (int k = (s0 / stepT + 1) * stepT; k - s0 <= st.durationS; k += stepT) c.vline(fvTx(l, k - s0), FGB - 8, 9, BLACK);
        // altitude: thick line
        Pt prev{0, 0};
        for (int x = 0; x < gw; x++) {
            Pt p{gx0 + x, ay(alt[x])};
            if (x) c.line(prev.x, prev.y, p.x, p.y, BLACK, 3);
            prev = p;
        }
        // small labels (16 px) on white boxes: altitudes on the left, times at the bottom by the time
        // axis (like XContest) - the upper part of the chart stays free for the altitude line
        auto tag = [&](int x, int base, const std::string& t, Align al) {
            int tw = Canvas::textWidth(t.c_str(), font_xs);
            int lx = al == CENTER ? x - tw / 2 : al == RIGHT ? x - tw : x;
            c.fillRect(lx - 3, base - 14, tw + 6, 19, WHITE);
            c.text(x, base, t, font_xs, BLACK, al);
        };
        for (float a = std::ceil(lo / stepA) * stepA; a <= hi; a += stepA) {
            int y = ay(a);
            if (y < FGT + 14 || y > FGB - 22) continue;  // not on the time labels
            std::snprintf(b, sizeof b, "%d m", (int)a);
            tag(gx0 + 2, y + 8, b, LEFT);
        }
        for (int k = (s0 / stepT + 1) * stepT; k - s0 <= st.durationS; k += stepT) {
            int x = fvTx(l, k - s0);
            std::string ts = fvClock(k % 86400);
            int tw = Canvas::textWidth(ts.c_str(), font_xs);
            if (x - tw / 2 > gx0 + 60 && x + tw / 2 < gx1) tag(x, FGB - 4, ts, CENTER);
        }
        c.hline(gx0, FGB + 1, gw, BLACK);
        // readout line: selected point, or a hint
        if (v.cursor >= 0 && v.cursor < (int)l.pts.size()) {
            const nav::FlightPoint& p = l.pts[v.cursor];
            int x = fvTx(l, p.t);
            c.line(x, FGT, x, FGB, BLACK, 2, 5);
            float va, kmh;
            fvRates(l, v.cursor, va, kmh);
            float g = NAN;  // terrain at this moment (precomputed profile)
            if (l.ground.size() > 1) {
                int gi = (int)((int64_t)p.t * ((int)l.ground.size() - 1) / std::max(1, st.durationS));
                int16_t gv = l.ground[std::max(0, std::min((int)l.ground.size() - 1, gi))];
                if (gv != nav::FlightLog::kNoGround) g = gv;
            }
            std::string agl;
            if (!std::isnan(g)) {
                std::snprintf(b, sizeof b, TR("  ·  %d m n.t.", "  ·  %d m AGL"), (int)std::lround(p.alt - g));
                agl = b;
            }
            std::snprintf(b, sizeof b, "%s  ·  %d m%s  ·  %+.1f m/s  ·  %d km/h", fvClock(fvLocal(u, l.startSec + p.t)).c_str(), (int)p.alt, agl.c_str(),
                          std::isnan(va) ? 0.0 : (double)va, std::isnan(kmh) ? 0 : (int)std::lround(kmh));
            const Font& rf = Canvas::textWidth(b, font_sb) <= FMW - 20 ? font_sb : font_s;
            c.text(FMX + 10, H - 10, trunc(b, rf, FMW - 20), rf, BLACK);
        } else {
            c.text(FMX + 10, H - 10, TR("dotknij profilu: punkt na mapie  ·  dotknij mapy: przesuń", "tap the profile: point on the map  ·  tap the map: move"), font_s, BLACK);
        }
    }

    // ---- data panel
    c.fillRect(0, 0, FPW, H, WHITE);
    drawStatusBar(c, SCR_SYSTEM, u, TR("ZAPISANY LOT", "SAVED FLIGHT"));
    card(c, 4, 44, FPW - 6, H - 5);
    std::snprintf(b, sizeof b, "%02d.%02d.%02d", l.day, l.month, l.year % 100);
    c.text(18, 78, b, font_s, BLACK);
    std::string tt = fvClock(fvLocal(u, l.startSec)) + "–" + fvClock(fvLocal(u, l.startSec + st.durationS));
    c.text(FPW - 20, 78, tt, font_s, BLACK, RIGHT);
    // tabs: FLIGHT | ANALYSIS
    {
        const int tw = (FPW - 36) / 2;
        for (int i = 0; i < 2; i++) {
            bool on = (i == 1) == v.showAnalysis;
            int x = 16 + i * (tw + 4);
            if (on) c.fillRoundRect(x, FTY, tw, FTH, 12, BLACK);
            else c.roundRect(x, FTY, tw, FTH, 12, BLACK, 2);
            c.text(x + tw / 2, FTY + 28, i ? TR("ANALIZA", "ANALYSIS") : TR("LOT", "FLIGHT"), font_s, on ? WHITE : BLACK, CENTER);
        }
    }
    int y = FTY + FTH + 34;
    auto row = [&](const char* lab, const std::string& val) {
        int vw = Canvas::textWidth(val.c_str(), font_sb);
        c.text(18, y, trunc(lab, font_s, FPW - 38 - vw - 12), font_s, BLACK);
        c.text(FPW - 20, y, val, font_sb, BLACK, RIGHT);
        y += 30;
    };
    auto head = [&](const char* t) {
        c.hline(18, y - 20, FPW - 38, BLACK);
        c.text(18, y + 2, t, font_s, BLACK);
        y += 30;
    };
    if (!v.showAnalysis) {
        row(TR("Czas lotu", "Airtime"), fmtDur((float)st.durationS) + " h");
        std::snprintf(b, sizeof b, "%.1f km", (double)st.distKm);
        row(TR("Ślad", "Track length"), b);
        std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(st.avgSpeedKmh));
        row(TR("Prędkość śr.", "Avg speed"), b);
        std::snprintf(b, sizeof b, "%d m", (int)std::lround(st.maxAlt - st.takeoffAlt));
        row(TR("Przewyższenie", "Max gain"), b);
        head(TR("MAKSYMALNIE", "MAXIMUM"));
        std::snprintf(b, sizeof b, "%d m", (int)std::lround(st.maxAlt));
        row(TR("wysokość", "altitude"), b);
        std::snprintf(b, sizeof b, "%.1f km", (double)st.maxDistKm);
        row(TR("od startu", "from takeoff"), b);
        std::snprintf(b, sizeof b, "%+.1f m/s", (double)st.maxClimb);
        row(TR("wznoszenie", "climb"), b);
        std::snprintf(b, sizeof b, "%+.1f m/s", (double)st.maxSink);
        row(TR("opadanie", "sink"), b);
        std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(st.maxSpeedKmh));
        row(TR("prędkość", "speed"), b);
        // one note line: skipped broken records (more important) or altitude source
        if (st.rejected > 0) {
            std::snprintf(b, sizeof b, TR("pominięto błędne odczyty: %d", "bad readings skipped: %d"), st.rejected);
            c.text(18, y - 6, trunc(b, font_s, FPW - 38), font_s, BLACK);
        } else if (!l.baro) {
            c.text(18, y - 6, trunc(TR("wysokość z GPS (bez barometru)", "GPS altitude (no barometer)"), font_s, FPW - 38), font_s, BLACK);
        }
    } else if (!v.an.ok) {
        c.text(18, y, TR("Za krótki lot", "Flight too short"), font_sb, BLACK);
        c.text(18, y + 30, TR("do analizy.", "to analyse."), font_sb, BLACK);
    } else {
        const nav::FlightAnalysis& a = v.an;
        auto dur = [](int sec) {  // "25 min" / "1:05 h"
            char t[16];
            int m = (sec + 30) / 60;
            if (m < 60) std::snprintf(t, sizeof t, "%d min", m);
            else std::snprintf(t, sizeof t, "%d:%02d h", m / 60, m % 60);
            return std::string(t);
        };
        if (a.windCover > 0.05f) {
            static const char* dirs[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            int d = (int)std::lround(a.windFromDeg / 45.f) % 8;
            std::snprintf(b, sizeof b, "%d km/h %s", (int)std::lround(a.windKmh), dirs[d]);
            row(TR("Wiatr śr.", "Avg wind"), b);
        } else {
            row(TR("Wiatr", "Wind"), TR("brak kółek", "no circles"));
        }
        head(TR("PRĘDKOŚĆ, TRYMERY", "AIRSPEED, TRIMMERS"));
        if (a.fastKmh > 0) {
            std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(a.slowKmh));
            row(TR("zamknięte", "closed"), b);
            std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(a.fastKmh));
            row(TR("otwarte", "open"), b);
        } else {
            std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(a.levelKmh));
            row(TR("lot poziomy", "level flight"), a.levelKmh > 0 ? b : "––");
        }
        head(TR("FAZY LOTU", "FLIGHT PHASES"));
        row(TR("wznoszenie", "climb"), a.tClimb ? dur(a.tClimb) : "––");
        row(TR("poziomo", "level"), dur(a.tLevelSlow + a.tLevelFast));
        if (a.glideKmh > 0 && a.glideSinkMs > 0.1f) {
            std::snprintf(b, sizeof b, "%d km/h", (int)std::lround(a.glideKmh));
            row(TR("szybowanie", "glide"), b);
            std::snprintf(b, sizeof b, "%.1f m/s", (double)a.glideSinkMs);
            row(TR("opadanie", "sink"), b);
        } else {
            row(TR("opadanie", "descent"), dur(a.tDescent));
        }
        if (v.fuelUsedL > 0 && st.durationS > 60) {
            std::snprintf(b, sizeof b, "%.1f l  %.1f l/h", (double)v.fuelUsedL, (double)(v.fuelUsedL / (st.durationS / 3600.f)));
            row(TR("paliwo", "fuel"), b);
        }
    }
    // [ DELETE ] [ CLOSE ]
    const int bw = FPW / 2 - 20;
    c.roundRect(14, FKY, bw, FKH, 14, BLACK, 3);
    c.text(14 + bw / 2, FKY + 37, TR("USUŃ", "DELETE"), font_sb, BLACK, CENTER);
    c.fillRoundRect(FPW / 2 + 2, FKY, bw, FKH, 14, BLACK);
    c.text(FPW / 2 + 2 + bw / 2, FKY + 37, TR("ZAMKNIJ", "CLOSE"), font_sb, WHITE, CENTER);

    if (v.askDelete) drawFlightDeleteAsk(c, v);
}

void drawFlightDeleteAsk(Canvas& c, const FlightView& v) {
    const int x0 = 120, w = W - 240;
    c.fillRoundRect(x0 - 6, FDY - 6, w + 12, FDH + 12, kCardR + 6, WHITE);
    c.fillRoundRect(x0, FDY, w, FDH, kCardR + 4, BLACK);
    c.text(W / 2, FDY + 56, TR("USUNĄĆ TEN LOT?", "DELETE THIS FLIGHT?"), font_l, WHITE, CENTER);
    c.text(W / 2, FDY + 96, trunc(v.title, font_sb, w - 40), font_sb, WHITE, CENTER);
    c.text(W / 2, FDY + 124, TR("pliki IGC i GPX znikną z karty", "the IGC and GPX files are removed from the card"), font_s, WHITE, CENTER);
    const int by = FDY + FDH - 84, hw = w / 2 - 30;
    c.fillRoundRect(x0 + 20, by, hw, 64, 18, WHITE);
    c.text(x0 + 20 + hw / 2, by + 34, TR("ANULUJ", "CANCEL"), font_m, BLACK, CENTER);
    c.text(x0 + 20 + hw / 2, by + 58, TR("KLAWISZ", "KEY"), font_s, BLACK, CENTER);
    c.roundRect(W / 2 + 10, by, hw, 64, 18, WHITE, 3);
    c.text(W / 2 + 10 + hw / 2, by + 34, TR("USUŃ", "DELETE"), font_m, WHITE, CENTER);
    c.text(W / 2 + 10 + hw / 2, by + 58, "BOOT", font_s, WHITE, CENTER);
}

void drawBoot(Canvas& c, const std::vector<std::string>& lines, const char* version) {
    c.clear(WHITE);
    c.text(W / 2, 110, "ParaNav", font_xl, BLACK, CENTER);
    c.text(W / 2, 150, std::string(TR("komputer motoparalotniowy  v", "paramotor flight computer  v")) + version, font_sb, BLACK, CENTER);
    int y = 210;
    for (auto& l : lines) {
        c.text(80, y, trunc(l, font_sb, W - 160), font_sb, BLACK);
        y += 32;
        if (y > 530) break;
    }
}

}  // namespace ui
