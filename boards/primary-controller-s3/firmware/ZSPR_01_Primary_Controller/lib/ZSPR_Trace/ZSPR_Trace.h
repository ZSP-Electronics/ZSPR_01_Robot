#pragma once

// Event trace for the CLI `trace` command.
//
//   ZTRACE(ztrace::SERVO, "slot %u moved to %d", slot, pos);
//
// Off at every boot. While off, a ZTRACE costs one flag test and its arguments are not
// evaluated. While on, the line is formatted into a fixed-size event and pushed on a queue
// without blocking; the CLI task drains the queue and does the printing. Nothing here ever
// writes to the serial port from the caller's task, so tracing from inside the servo lock or
// the UI task cannot stall them. If the queue fills, events are dropped and the CLI reports
// how many.
//
// Callers log CHANGES only (a new target, a limit entered, an expression set). Keeping the
// output quiet is the caller's job, not this header's.
//
// Off the ESP32 (the face host test) everything compiles to nothing.

#include <stdint.h>

namespace ztrace
{
enum Cat : uint8_t
{
    SERVO = 1, // positions written, limits, calibration, torque, wheel speed
    ARM = 2,   // arm extend / retract sequence
    FACE = 4,  // expression, colour, shape and animation settings
    ALL = SERVO | ARM | FACE
};
} // namespace ztrace

#ifdef ARDUINO_ARCH_ESP32

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace ztrace
{
constexpr uint8_t QUEUE_DEPTH = 64;
constexpr size_t MSG_LEN = 112;

struct Event
{
    uint32_t ms;
    uint8_t cat;
    char msg[MSG_LEN];
};

inline volatile uint8_t g_mask = 0;
inline QueueHandle_t g_queue = nullptr;
inline volatile uint32_t g_dropped = 0;

inline bool enabled(uint8_t cat) { return (g_mask & cat) != 0; }
inline uint8_t mask() { return g_mask; }

// Called from the CLI task. 0 turns tracing off and throws away anything still queued.
inline void setMask(uint8_t m)
{
    m &= ALL;
    if (m && !g_queue)
        g_queue = xQueueCreate(QUEUE_DEPTH, sizeof(Event));
    if (!g_queue)
        m = 0;
    if (g_queue)
        xQueueReset(g_queue);
    g_dropped = 0;
    g_mask = m;
}

inline const char *catName(uint8_t cat)
{
    switch (cat)
    {
    case SERVO: return "SERVO";
    case ARM:   return "ARM";
    case FACE:  return "FACE";
    default:    return "?";
    }
}

void log(uint8_t cat, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

inline void log(uint8_t cat, const char *fmt, ...)
{
    QueueHandle_t q = g_queue;
    if (!q || !(g_mask & cat))
        return;
    Event e;
    e.ms = millis();
    e.cat = cat;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e.msg, MSG_LEN, fmt, ap);
    va_end(ap);
    if (xQueueSend(q, &e, 0) != pdTRUE)
        g_dropped = g_dropped + 1;
}

// Prints (or, with out == nullptr, discards) everything queued. Called from the CLI task.
inline void drain(Print *out)
{
    QueueHandle_t q = g_queue;
    if (!q)
        return;
    Event e;
    while (xQueueReceive(q, &e, 0) == pdTRUE)
    {
        if (out)
            out->printf("> %8lu [%s] %s\r\n", (unsigned long)e.ms, catName(e.cat), e.msg);
    }
    const uint32_t d = g_dropped;
    if (d)
    {
        g_dropped = 0;
        if (out)
            out->printf("> [trace] %lu events dropped (output could not keep up)\r\n", (unsigned long)d);
    }
}
} // namespace ztrace

#define ZTRACE(cat, ...)                     \
    do                                       \
    {                                        \
        if (ztrace::enabled(cat))            \
            ztrace::log((cat), __VA_ARGS__); \
    } while (0)

#else // not the ESP32

namespace ztrace
{
inline bool enabled(uint8_t) { return false; }
} // namespace ztrace

#define ZTRACE(cat, ...) \
    do                   \
    {                    \
    } while (0)

#endif
