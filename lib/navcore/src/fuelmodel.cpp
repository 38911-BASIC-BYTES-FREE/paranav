#include "fuelmodel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nav {

namespace {

const char* kHeader =
    "date,time,igc,profile,airtime_s,fuel_start_l,fuel_end_l,t_climb_s,t_level_slow_s,t_level_fast_s,t_descent_s,"
    "climb_avg_ms,wind_cover,wind_kmh,wind_from_deg,level_kmh,slow_kmh,fast_kmh,fast_share,glide_kmh,glide_sink_ms";

std::string clean(const std::string& s) {  // no separators or line breaks inside a field
    std::string r = s;
    for (char& c : r)
        if (c == ',' || c == '\n' || c == '\r') c = ' ';
    return r;
}

std::vector<std::string> split(const std::string& l) {
    std::vector<std::string> v;
    size_t a = 0;
    while (true) {
        size_t c = l.find(',', a);
        v.push_back(l.substr(a, c == std::string::npos ? std::string::npos : c - a));
        if (c == std::string::npos) break;
        a = c + 1;
    }
    return v;
}

void writeLine(FILE* f, const FlightRecord& r) {
    const FlightAnalysis& a = r.an;
    std::fprintf(f, "%s,%s,%s,%s,%d,%.1f,%.1f,%d,%d,%d,%d,%.2f,%.2f,%.1f,%.0f,%.1f,%.1f,%.1f,%.2f,%.1f,%.2f\n",
                 clean(r.date).c_str(), clean(r.time).c_str(), clean(r.igc).c_str(), clean(r.profile).c_str(), r.airtimeS,
                 (double)r.fuelStartL, (double)r.fuelEndL, a.tClimb, a.tLevelSlow, a.tLevelFast, a.tDescent,
                 (double)a.climbAvgMs, (double)a.windCover, (double)a.windKmh, (double)a.windFromDeg, (double)a.levelKmh,
                 (double)a.slowKmh, (double)a.fastKmh, (double)a.fastShare, (double)a.glideKmh, (double)a.glideSinkMs);
}

// Gaussian elimination, n <= 6; false if singular
bool solve(double a[6][7], int n, double* x) {
    for (int c = 0; c < n; c++) {
        int piv = c;
        for (int r = c + 1; r < n; r++)
            if (std::fabs(a[r][c]) > std::fabs(a[piv][c])) piv = r;
        if (std::fabs(a[piv][c]) < 1e-12) return false;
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

float median(std::vector<float> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

}  // namespace

std::vector<FlightRecord> loadRecords(const char* path) {
    std::vector<FlightRecord> v;
    FILE* f = std::fopen(path, "r");
    if (!f) return v;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        std::string l = line;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.empty() || l.compare(0, 5, "date,") == 0 || l[0] == '#') continue;
        auto c = split(l);
        if (c.size() < 21) continue;
        FlightRecord r;
        r.date = c[0];
        r.time = c[1];
        r.igc = c[2];
        r.profile = c[3];
        r.airtimeS = std::atoi(c[4].c_str());
        r.fuelStartL = (float)std::atof(c[5].c_str());
        r.fuelEndL = (float)std::atof(c[6].c_str());
        FlightAnalysis& a = r.an;
        a.tClimb = std::atoi(c[7].c_str());
        a.tLevelSlow = std::atoi(c[8].c_str());
        a.tLevelFast = std::atoi(c[9].c_str());
        a.tDescent = std::atoi(c[10].c_str());
        a.climbAvgMs = (float)std::atof(c[11].c_str());
        a.windCover = (float)std::atof(c[12].c_str());
        a.windKmh = (float)std::atof(c[13].c_str());
        a.windFromDeg = (float)std::atof(c[14].c_str());
        a.levelKmh = (float)std::atof(c[15].c_str());
        a.slowKmh = (float)std::atof(c[16].c_str());
        a.fastKmh = (float)std::atof(c[17].c_str());
        a.fastShare = (float)std::atof(c[18].c_str());
        a.glideKmh = (float)std::atof(c[19].c_str());
        a.glideSinkMs = (float)std::atof(c[20].c_str());
        a.ok = a.tClimb + a.tLevelSlow + a.tLevelFast + a.tDescent > 0;
        v.push_back(r);
    }
    std::fclose(f);
    return v;
}

bool saveRecords(const char* path, const std::vector<FlightRecord>& v) {
    FILE* f = std::fopen(path, "w");
    if (!f) return false;
    std::fprintf(f, "%s\n", kHeader);
    for (const auto& r : v) writeLine(f, r);
    std::fclose(f);
    return true;
}

bool appendRecord(const char* path, const FlightRecord& r) {
    FILE* t = std::fopen(path, "r");
    bool exists = t != nullptr;
    if (t) std::fclose(t);
    FILE* f = std::fopen(path, "a");
    if (!f) return false;
    if (!exists) std::fprintf(f, "%s\n", kHeader);
    writeLine(f, r);
    std::fclose(f);
    return true;
}

FuelModel fitFuel(const std::vector<FlightRecord>& all, const std::string& profile, float priorLph) {
    FuelModel m;
    const double B0 = 0.2;
    const double A0 = priorLph > 0.5f ? priorLph : 3.5;
    // the last 10 flights of this profile with a plausible fuel measurement (newest first)
    std::vector<const FlightRecord*> rs;
    for (auto it = all.rbegin(); it != all.rend() && rs.size() < 10; ++it) {
        const FlightRecord& r = *it;
        if (r.profile != profile || r.airtimeS < 300) continue;
        float u = r.usedL();
        if (u <= 0) continue;
        float lph = u / (r.airtimeS / 3600.f);
        if (lph < 0.5f || lph > 15.f) continue;
        rs.push_back(&r);
    }
    // learned airspeeds: from all flights of the profile (fuel data not needed)
    std::vector<float> sl, fa;
    for (auto it = all.rbegin(); it != all.rend() && sl.size() < 10; ++it) {
        if (it->profile != profile || !it->an.ok) continue;
        if (it->an.slowKmh > 10) sl.push_back(it->an.slowKmh);
        if (it->an.fastKmh > 10) fa.push_back(it->an.fastKmh);
    }
    m.slowKmh = median(sl);
    m.fastKmh = median(fa);
    m.nTrim = (int)fa.size();
    m.n = (int)rs.size();
    if (rs.empty()) {
        m.A = (float)A0;
        m.B = (float)B0;
        return m;
    }
    // A, B: weighted least squares with soft priors (B -> 0.2 l with few flights)
    {
        double a[6][7] = {};
        double w = 1;
        for (const FlightRecord* r : rs) {
            double t = r->airtimeS / 3600.0, u = r->usedL();
            a[0][0] += w * t * t; a[0][1] += w * t; a[0][2] += w * t * u;
            a[1][0] += w * t;     a[1][1] += w;     a[1][2] += w * u;
            w *= 0.85;  // older flights weigh less
        }
        const double lA = 0.02, lB = 1.0;
        a[0][0] += lA; a[0][2] += lA * A0;
        a[1][1] += lB; a[1][2] += lB * B0;
        double x[2];
        double sol[6][7];
        for (int r = 0; r < 2; r++) {
            sol[r][0] = a[r][0]; sol[r][1] = a[r][1]; sol[r][2] = a[r][2];
        }
        if (solve(sol, 2, x)) {
            m.A = (float)std::max(0.5, std::min(15.0, x[0]));
            m.B = (float)std::max(0.0, std::min(2.0, x[1]));
        } else {
            m.A = (float)A0;
            m.B = (float)B0;
        }
    }
    // phases: from 8 flights with analysis
    std::vector<const FlightRecord*> ph;
    for (const FlightRecord* r : rs)
        if (r->an.ok) ph.push_back(r);
    if (ph.size() >= 8) {
        // unknowns: climb, level slow, level fast, descent, B; priors around the single A
        const double prior[5] = {1.4 * m.A, m.A, 1.15 * m.A, 0.4 * m.A, m.B};
        const double lam[5] = {0.3, 0.3, 0.3, 0.3, 1.0};
        double a[6][7] = {};
        double w = 1;
        for (const FlightRecord* r : ph) {
            double t[5] = {r->an.tClimb / 3600.0, r->an.tLevelSlow / 3600.0, r->an.tLevelFast / 3600.0,
                           r->an.tDescent / 3600.0, 1.0};
            // phase times cover the analysed part; scale them to the airtime
            double sum = t[0] + t[1] + t[2] + t[3], at = r->airtimeS / 3600.0;
            if (sum > 0.01)
                for (int k = 0; k < 4; k++) t[k] *= at / sum;
            double u = r->usedL();
            for (int i = 0; i < 5; i++) {
                for (int j = 0; j < 5; j++) a[i][j] += w * t[i] * t[j];
                a[i][5] += w * t[i] * u;
            }
            w *= 0.85;
        }
        for (int i = 0; i < 5; i++) {
            a[i][i] += lam[i];
            a[i][5] += lam[i] * prior[i];
        }
        double sol[6][7], x[5];
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 6; c++) sol[r][c] = a[r][c];
        // solve() wants the right-hand side in column n
        for (int r = 0; r < 5; r++) sol[r][5] = a[r][5];
        if (solve(sol, 5, x)) {
            m.phases = true;
            m.aClimb = (float)std::max(0.0, x[0]);
            m.aSlow = (float)std::max(0.0, x[1]);
            m.aFast = (float)std::max(0.0, x[2]);
            m.aDescent = (float)std::max(0.0, x[3]);
        }
    }
    return m;
}

float litresPerKm(float lph, float airKmh, float headwindKmh) {
    float gs = airKmh - headwindKmh;
    if (gs < 5) return 1e9f;
    return lph / gs;
}

}  // namespace nav
