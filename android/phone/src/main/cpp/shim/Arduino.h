// Phone build (Android NDK): the few Arduino / ESP32 functions the firmware's main.cpp uses.
#pragma once
#include <android/log.h>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

uint32_t millis();
uint32_t micros();
void delay(uint32_t ms);

class PhoneSerial {
public:
    void begin(unsigned long) {}
    void setTxTimeoutMs(int) {}
    int printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
        va_list a;
        va_start(a, fmt);
        __android_log_vprint(ANDROID_LOG_INFO, "ParaNav", fmt, a);
        va_end(a);
        return 0;
    }
    void println(const char* s) { __android_log_write(ANDROID_LOG_INFO, "ParaNav", s); }
    void println(const std::string& s) { println(s.c_str()); }
    void print(const char* s) { __android_log_write(ANDROID_LOG_INFO, "ParaNav", s); }
};
extern PhoneSerial Serial;

inline uint32_t esp_random() { return (uint32_t)arc4random(); }

#define SET_LOOP_TASK_STACK_SIZE(n) static_assert((n) > 0, "")

// FreeRTOS
typedef void (*TaskFunction_t)(void*);
typedef void* TaskHandle_t;
int xTaskCreatePinnedToCore(TaskFunction_t f, const char* name, uint32_t stack, void* arg, int prio, TaskHandle_t* h, int core);
void vTaskDelay(uint32_t ticks);  // 1 tick = 1 ms
