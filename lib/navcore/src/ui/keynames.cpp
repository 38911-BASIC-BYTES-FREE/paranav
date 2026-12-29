#include "keynames.h"

#include <cctype>
#include <cstring>
#include <utility>

namespace ui {
namespace {
// button names on the phone: functions instead of the LilyGO's KEY / BOOT
struct Repl {
    const char* from;
    const char* to;
};
const Repl kReplPl[] = {
    {"KLAWISZ: dalej / przytrzymaj = wybierz     BOOT: wstecz / przytrzymaj = wyjdź",
     "DALEJ / WSTECZ: następna / poprzednia   WYBIERZ   CEL: wyjdź   ·   dotyk"},
    {"KLAWISZ: następna strona   BOOT: poprzednia   przytrzymaj: powrót", "DALEJ / WSTECZ: strony   WYBIERZ: powrót   ·   przesuń palcem"},
    {"przytrzymaj KLAWISZ", "WYBIERZ"}, {"KLAWISZ długo", "WYBIERZ"}, {"KLAWISZ krótko", "DALEJ"},
    {"przytrzymaj BOOT", "CEL"},        {"BOOT długo", "CEL"},        {"BOOT krótko", "WSTECZ"},
    {"KLAWISZEM", "przyciskiem DALEJ"}, {"KLAWISZA", "przycisku DALEJ"}, {"KLAWISZ", "DALEJ"}, {"BOOT", "WSTECZ"},
};
const Repl kReplEn[] = {
    {"KEY: next / hold = select     BOOT: back / hold = exit", "NEXT / BACK: next / previous   SELECT   TARGET: exit   ·   touch"},
    {"KEY: next page   BOOT: previous   hold: back", "NEXT / BACK: pages   SELECT: back   ·   swipe"},
    {"hold KEY", "SELECT"}, {"KEY long", "SELECT"}, {"KEY short", "NEXT"},
    {"hold BOOT", "TARGET"}, {"BOOT long", "TARGET"}, {"BOOT short", "BACK"},
    {"KEY", "NEXT"}, {"BOOT", "BACK"},
};
}  // namespace

std::string phoneKeyNames(const char* s) {
    if (!std::strstr(s, "KLAWISZ") && !std::strstr(s, "BOOT") && !std::strstr(s, "KEY")) return s;
    std::string r = s;
    for (const auto& t : {std::make_pair(kReplPl, sizeof kReplPl / sizeof *kReplPl), std::make_pair(kReplEn, sizeof kReplEn / sizeof *kReplEn)})
        for (size_t i = 0; i < t.second; i++) {
            const Repl& rp = t.first[i];
            size_t n = std::strlen(rp.from), at = 0;
            while ((at = r.find(rp.from, at)) != std::string::npos) {
                // whole words only ("KEY" must not hit "MONKEY")
                bool lw = at == 0 || !std::isalpha((unsigned char)r[at - 1]);
                bool rw = at + n >= r.size() || !std::isalpha((unsigned char)r[at + n]);
                if (lw && rw) {
                    r.replace(at, n, rp.to);
                    at += std::strlen(rp.to);
                } else {
                    at += n;
                }
            }
        }
    return r;
}

}  // namespace ui
