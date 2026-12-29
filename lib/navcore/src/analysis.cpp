#include "analysis.h"

#include <algorithm>
#include <cmath>

#include "geo.h"
#include "wind.h"
#include "yield.h"

namespace nav {

namespace {

struct Seg {
    int t0, t1;
    float ve, vn;     // ground velocity, km/h (east, north)
    float vario;      // m/s
    bool hasWind = false;
    float we = 0, wn = 0;  // wind vector (blowing towards), km/h
    float air = 0;    // airspeed, km/h
    int phase = 0;    // 0 climb, 1 level, 2 descent
};

constexpr int kSegS = 10;
constexpr float kLevelMs = 0.7f;

float median(std::vector<float> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

// Speed class of a segment for the wind fit: climb, level slow, level fast, descent. Each class has
// its own airspeed (circle radius), the wind (common centre) is shared.
constexpr int kClasses = 4;

int segClass(const Seg& s, float split) {
    if (s.phase == 0) return 0;
    if (s.phase == 2) return 3;
    return s.hasWind && s.air > split ? 2 : 1;
}

// Gaussian elimination with partial pivoting; a is n x (n+1)
bool solveLin(double a[6][7], int n, double* x) {
    for (int c = 0; c < n; c++) {
        int piv = c;
        for (int r = c + 1; r < n; r++)
            if (std::fabs(a[r][c]) > std::fabs(a[piv][c])) piv = r;
        if (std::fabs(a[piv][c]) < 1e-9) return false;
        if (piv != c)
            for (int k = 0; k <= n; k++) std::swap(a[c][k], a[piv][k]);
        for (int r = 0; r < n; r++) {
            if (r == c) continue;
            double f = a[r][c] / a[c][c];
            for (int k = c; k <= n; k++) a[r][k] -= f * a[c][k];
        }
    }
    for (int i = 0; i < n; i++) x[i] = a[i][n] / a[i][i];
    return true;
}

// Wind from the segments [a, b): ground velocities of each class lie on a circle around the wind
// vector (Kasa fit with a shared centre: 2 v.w + c_k = |v|^2, c_k = r_k^2 - |w|^2, linear).
// split < 0: one class for everything (first pass). Needs headings in at least 5 of 12 sectors
// within classes that see 3+ sectors, and a good fit.
bool fitWind(const std::vector<Seg>& s, size_t a, size_t b, float split, float& we, float& wn, int minSec = 5,
             float maxRms = 8.f) {
    struct P {
        float x, y;
        int k;
    };
    std::vector<P> pts;
    bool sector[kClasses][12] = {};
    for (size_t i = a; i < b; i++) {
        float gs = std::hypot(s[i].ve, s[i].vn);
        if (gs < 5 || s[i].vario > 2.5f) continue;  // standing / strong climb (airspeed not steady)
        int k = split < 0 ? 0 : segClass(s[i], split);
        pts.push_back({s[i].ve, s[i].vn, k});
        float hdg = std::atan2(s[i].ve, s[i].vn) * 180.f / (float)kPi;
        sector[k][((int)std::floor((hdg + 360.f) / 30.f)) % 12] = true;
    }
    // classes that constrain the centre (3+ directions); the others are left out
    int col[kClasses], nk = 0, nsec = 0;
    bool anySec[12] = {};
    for (int k = 0; k < kClasses; k++) {
        int c = 0;
        for (bool q : sector[k]) c += q;
        col[k] = -1;
        if (c >= 3) {
            col[k] = 2 + nk++;
            for (int j = 0; j < 12; j++) anySec[j] |= sector[k][j];
        }
    }
    for (bool q : anySec) nsec += q;
    if (nk == 0 || nsec < minSec) return false;
    int n = 2 + nk, used = 0;
    double m[6][7] = {};
    for (const P& p : pts) {
        if (col[p.k] < 0) continue;
        double row[6] = {2.0 * p.x, 2.0 * p.y, 0, 0, 0, 0};
        row[col[p.k]] = 1;
        double rhs = (double)p.x * p.x + (double)p.y * p.y;
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n; j++) m[i][j] += row[i] * row[j];
            m[i][n] += row[i] * rhs;
        }
        used++;
    }
    if (used < 8) return false;
    double x[6];
    if (!solveLin(m, n, x)) return false;
    double w2 = x[0] * x[0] + x[1] * x[1];
    // radii and fit quality
    double r[kClasses] = {};
    for (int k = 0; k < kClasses; k++) {
        if (col[k] < 0) continue;
        double r2 = x[col[k]] + w2;
        if (r2 < 15.0 * 15.0 || r2 > 100.0 * 100.0) return false;
        r[k] = std::sqrt(r2);
    }
    double se = 0;
    for (const P& p : pts) {
        if (col[p.k] < 0) continue;
        double d = std::hypot(p.x - x[0], p.y - x[1]) - r[p.k];
        se += d * d;
    }
    if (std::sqrt(se / used) > maxRms || std::sqrt(w2) > 70) return false;
    we = (float)x[0];
    wn = (float)x[1];
    return true;
}

// trimmer split from level airspeeds (2-means from the quartiles); false if one setting only
bool trimSplit(const std::vector<float>& lv, float& c1, float& c2, float& share) {
    if (lv.size() < 6) return false;
    std::vector<float> srt = lv;
    std::sort(srt.begin(), srt.end());
    c1 = srt[srt.size() / 4];
    c2 = srt[srt.size() * 3 / 4];
    for (int it = 0; it < 20; it++) {
        double s1 = 0, s2 = 0;
        int n1 = 0, n2 = 0;
        for (float v : lv)
            if (std::fabs(v - c1) <= std::fabs(v - c2)) s1 += v, n1++;
            else s2 += v, n2++;
        if (!n1 || !n2) return false;
        c1 = (float)(s1 / n1);
        c2 = (float)(s2 / n2);
    }
    int nFast = 0;
    float mid = (c1 + c2) / 2;
    for (float v : lv) nFast += v > mid;
    share = (float)nFast / lv.size();
    return c2 - c1 >= 6 && share >= 0.15f && share <= 0.85f;
}

// Circles (turns of 300+ degrees within 3 min): wind from each, one airspeed - the reliable first
// estimate, before the trimmer settings are known.
struct WinFit {
    int tc;
    float we, wn;
};

std::vector<WinFit> circleWinds(const std::vector<FlightPoint>& p) {
    // 2 s ground velocity samples
    struct V {
        int t;
        float ve, vn, hdg;
    };
    std::vector<V> v;
    for (size_t i = 0; i + 1 < p.size();) {
        size_t j = i + 1;
        while (j + 1 < p.size() && p[j].t - p[i].t < 2) j++;
        int dt = p[j].t - p[i].t;
        if (dt >= 1 && dt <= 4) {
            double dn = (p[j].lat - p[i].lat) * 111195.0;
            double de = (p[j].lon - p[i].lon) * 111195.0 * std::cos(p[i].lat * kDeg2Rad);
            float ve = (float)(de / dt * 3.6), vn = (float)(dn / dt * 3.6);
            float vz = (float)(p[j].alt - p[i].alt) / dt;
            if (std::hypot(ve, vn) > 5 && vz < 2.5f) v.push_back({(p[i].t + p[j].t) / 2, ve, vn, std::atan2(ve, vn)});
        }
        i = j;
        maybeYield(200);
    }
    std::vector<WinFit> out;
    auto dh = [&](size_t k) {
        double d = v[k].hdg - v[k - 1].hdg;
        while (d > kPi) d -= 2 * kPi;
        while (d < -kPi) d += 2 * kPi;
        return d;
    };
    size_t i = 1;
    while (i < v.size()) {
        // a turn of 330+ degrees within 2 min, without gaps
        double turn = 0;
        size_t j = i;
        bool found = false;
        for (; j < v.size() && v[j].t - v[i - 1].t <= 120; j++) {
            if (v[j].t - v[j - 1].t > 6) break;
            turn += dh(j);
            if (std::fabs(turn) >= 330 * kDeg2Rad) {
                found = true;
                break;
            }
        }
        if (!found) {
            i++;
            continue;
        }
        // drop the straight part in front of the turn
        size_t a = i;
        while (a < j && std::fabs(turn - dh(a)) >= 330 * kDeg2Rad) turn -= dh(a), a++;
        size_t n = j - a + 2;  // samples a-1 .. j
        bool ok = false;
        if (n >= 8) {
            std::vector<float> x, y;
            for (size_t k = a - 1; k <= j; k++) x.push_back(v[k].ve), y.push_back(v[k].vn);
            float cx, cy, r, rms;
            if (WindEstimator::fitCircle(x.data(), y.data(), (int)x.size(), cx, cy, r, rms) && r >= 15 && r <= 100 &&
                rms <= 5 && std::hypot(cx, cy) <= 70) {
                out.push_back({(v[a - 1].t + v[j].t) / 2, cx, cy});
                ok = true;
            }
        }
        i = ok ? j + 1 : i + 1;
    }
    return out;
}

// wind for every segment: from the given fits (nearest centre within 15 min), else the whole-flight
// fit; then airspeeds. Returns false if no segment got a wind.
int nearest(const std::vector<WinFit>& w, int tc) {
    int best = -1, bd = 900;
    for (int k = 0; k < (int)w.size(); k++) {
        int d = std::abs(w[k].tc - tc);
        if (d <= bd) bd = d, best = k;
    }
    return best;
}

// circles (most reliable) first, then the windows
bool applyWind(std::vector<Seg>& seg, const std::vector<WinFit>& circles, const std::vector<WinFit>& wins, bool global,
               float gwe, float gwn) {
    bool any = false;
    for (auto& s : seg) {
        int tc = (s.t0 + s.t1) / 2;
        int c = nearest(circles, tc), w = c < 0 ? nearest(wins, tc) : -1;
        s.hasWind = false;
        if (c >= 0) s.hasWind = true, s.we = circles[c].we, s.wn = circles[c].wn;
        else if (w >= 0) s.hasWind = true, s.we = wins[w].we, s.wn = wins[w].wn;
        else if (global) s.hasWind = true, s.we = gwe, s.wn = gwn;
        s.air = s.hasWind ? std::hypot(s.ve - s.we, s.vn - s.wn) : 0;
        any |= s.hasWind;
    }
    return any;
}

// circles, else sliding 10 min windows (step 5 min) with one airspeed per phase / trimmer setting (split < 0:
// one airspeed for everything), plus the circles
bool assignWind(std::vector<Seg>& seg, float split, const std::vector<WinFit>& circles) {
    float gwe = 0, gwn = 0;
    bool global = fitWind(seg, 0, seg.size(), split, gwe, gwn);
    const int win = 600 / kSegS, stepW = 300 / kSegS;
    std::vector<WinFit> wins;
    for (size_t w0 = 0; w0 < seg.size(); w0 += stepW) {
        size_t w1 = std::min(seg.size(), w0 + win);
        float we, wn;
        if (fitWind(seg, w0, w1, split, we, wn)) wins.push_back({(seg[w0].t0 + seg[w1 - 1].t1) / 2, we, wn});
        if (w1 == seg.size()) break;
        maybeYield(1);
    }
    return applyWind(seg, circles, wins, global, gwe, gwn);
}

std::vector<float> levelAir(const std::vector<Seg>& seg) {
    std::vector<float> lv;
    for (const auto& s : seg)
        if (s.phase == 1 && s.hasWind && s.air > 10) lv.push_back(s.air);
    return lv;
}

}  // namespace

FlightAnalysis analyzeFlight(const FlightLog& log) {
    FlightAnalysis a;
    const auto& p = log.pts;
    if (p.size() < 10 || log.st.durationS < 180) return a;

    // 10 s segments
    std::vector<Seg> seg;
    size_t i = 0;
    while (i + 1 < p.size()) {
        size_t j = i + 1;
        while (j + 1 < p.size() && p[j].t - p[i].t < kSegS) j++;
        int dt = p[j].t - p[i].t;
        if (dt >= kSegS / 2 && dt <= 3 * kSegS) {
            double dn = (p[j].lat - p[i].lat) * 111195.0;
            double de = (p[j].lon - p[i].lon) * 111195.0 * std::cos(p[i].lat * kDeg2Rad);
            Seg s;
            s.t0 = p[i].t;
            s.t1 = p[j].t;
            s.ve = (float)(de / dt * 3.6);
            s.vn = (float)(dn / dt * 3.6);
            s.vario = (float)(p[j].alt - p[i].alt) / dt;
            s.phase = s.vario > kLevelMs ? 0 : s.vario < -kLevelMs ? 2 : 1;
            seg.push_back(s);
        }
        i = j;
        maybeYield(50);
    }
    if (seg.size() < 12) return a;

    // wind: first one airspeed for everything, then separate airspeeds per phase / trimmer setting
    auto circles = circleWinds(p);
    if (!applyWind(seg, circles, {}, false, 0, 0)) assignWind(seg, -1, circles);
    float split = 1e9f, c1 = 0, c2 = 0, share = 0;
    for (int pass = 0; pass < 3; pass++) {
        auto lv = levelAir(seg);
        float sp = trimSplit(lv, c1, c2, share) ? (c1 + c2) / 2 : 1e9f;
        if (pass > 0 && sp == split) break;
        split = sp;
        assignWind(seg, split, circles);
    }
    double sumWe = 0, sumWn = 0;
    int tAll = 0, tWind = 0;
    for (auto& s : seg) {
        int dt = s.t1 - s.t0;
        tAll += dt;
        if (s.hasWind) {
            sumWe += s.we * dt;
            sumWn += s.wn * dt;
            tWind += dt;
        }
    }
    a.windCover = tAll ? (float)tWind / tAll : 0;
    if (tWind) {
        float we = (float)(sumWe / tWind), wn = (float)(sumWn / tWind);
        a.windKmh = std::hypot(we, wn);
        a.windFromDeg = std::fmod(std::atan2(-we, -wn) * 180.f / (float)kPi + 360.f, 360.f);
    }

    // level-flight airspeeds: two trimmer settings?
    {
        auto lv = levelAir(seg);
        if (lv.size() >= 6) {
            a.levelKmh = median(lv);
            if (trimSplit(lv, c1, c2, share)) {
                a.slowKmh = c1;
                a.fastKmh = c2;
                a.fastShare = share;
                split = (c1 + c2) / 2;
            } else {
                a.slowKmh = a.levelKmh;
                split = 1e9f;
            }
        }
    }

    // phase times, climb, glide
    double climbSum = 0;
    int climbT = 0;
    std::vector<float> gAir, gSink;
    for (const auto& s : seg) {
        int dt = s.t1 - s.t0;
        if (s.phase == 0) {
            a.tClimb += dt;
            climbSum += s.vario * dt;
            climbT += dt;
        } else if (s.phase == 2) {
            a.tDescent += dt;
            if (s.hasWind && s.air > 15 && s.vario > -4.f) gAir.push_back(s.air), gSink.push_back(-s.vario);
        } else if (s.hasWind && s.air > split) {
            a.tLevelFast += dt;
        } else {
            a.tLevelSlow += dt;
        }
    }
    a.climbAvgMs = climbT ? (float)(climbSum / climbT) : 0;
    if (gAir.size() >= 6) {
        a.glideKmh = median(gAir);
        a.glideSinkMs = median(gSink);
    }
    a.ok = true;
    return a;
}

}  // namespace nav
