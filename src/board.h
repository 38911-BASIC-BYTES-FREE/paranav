// Hardware abstraction for LilyGO T5 E-Paper S3 Pro: e-paper, buttons, touch, battery, SD.
#pragma once
#include <Arduino.h>

#include <string>

namespace board {

// ---- e-paper
bool displayInit(int vcomMv);
uint8_t* framebuffer();                 // 960x540, 4 bpp, epdiy layout
void displayUpdate(bool full);          // full = flashing GC16 refresh (clears ghosting)
int displayTemperature();

// ---- buttons & touch (polled in an input task -> event queue)
enum class Ev : uint8_t {
    None, KeyShort, KeyLong, BootShort, BootLong, Tap,
    PowerArm,     // both buttons held for 1 s  -> show "hold to power off"
    PowerCancel,  // released before 3 s
    PowerOff,     // both buttons held for 3 s
    BothShort,    // both buttons pressed together and released before 1 s -> backlight toggle
    // touch gestures (ParaNav Phone; the LilyGO touch panel reports taps only)
    Swipe,        // dx = -1 finger moved left, +1 right; dy = -1 up, +1 down
    Zoom,         // pinch: dx = +1 zoom in, -1 out; x, y = the centre of the fingers
    Pan           // drag: dx, dy = movement in screen pixels; x, y = where it started
};
struct Event {
    Ev type = Ev::None;
    int16_t x = 0, y = 0;  // for Tap, in logical screen coordinates
    int16_t dx = 0, dy = 0;  // Swipe / Zoom / Pan
};
void inputStart(bool flip180);
void inputSetFlip(bool flip180);
bool inputGet(Event& e);                 // non-blocking
void lastTouch(int& x, int& y);

// ---- battery (BQ27220 fuel gauge)
struct Battery {
    bool ok = false;
    int pct = -1;
    float volts = 0;
    int ma = 0;
    int minutesLeft = -1;
    bool charging = false;
    int chgStat = -1;        // BQ25896 REG0B CHRG_STAT: 0 not charging, 1 pre-charge, 2 fast (CC/CV), 3 done
    int minutesToFull = -1;  // BQ27220 TimeToFull (-1 unknown)
    int remMah = -1, fullMah = -1;  // BQ27220 RemainingCapacity / FullChargeCapacity
    const char* source = "–";
};
bool batteryInit();
Battery batteryRead();

// ---- power (BQ25896 charger)
// True during a full e-paper refresh and 1 s after it: the panel's high-voltage supply disturbs
// the wired MS5611 (~2 m altitude jump), so the vario ignores those samples.
bool baroBlanked();
bool usbPowered();   // VBUS present -> software power-off not possible
bool powerOff();     // BATFET off (ship mode). Wake: PWR/QON button or plugging USB. false if USB present.

// ---- front light (PT4103 LED driver, PWM on GPIO11, <= 1 kHz)
void backlight(int percent);  // 0 = off

// ---- diagnostics
std::string i2cScan();  // e.g. "20 51 55 5D 68 6B 77"

// ---- SD card (mounted at /sd for stdio access)
bool sdInit();
float sdFreeMb();

}  // namespace board
