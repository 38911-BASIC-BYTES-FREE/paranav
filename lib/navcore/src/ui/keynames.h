// ParaNav Phone: names of the four button functions (DALEJ / WYBIERZ / WSTECZ / CEL, English NEXT /
// SELECT / BACK / TARGET) instead of the LilyGO's KEY / BOOT short / long. Used as Canvas::textFilter.
#pragma once
#include <string>

namespace ui {
std::string phoneKeyNames(const char* s);
}
