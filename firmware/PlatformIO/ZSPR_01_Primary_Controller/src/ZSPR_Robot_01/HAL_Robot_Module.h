#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>


#include "KTS1622.h"

#include "peripheral_config.h"
#include "hardware_config.h"
#include "board_io.h"
#include "Universal_Module.h"
#include "Servo_Module.h"
#include "Display_Module.h"
#include "CLI_Module.h"

#include "Bottango_Module.h"
#include "Current_Module.h"
#include "IMU_Module.h"
#include "TOF_Module.h"
#include "SDCard_Module.h"
#include "Battery_Module.h"
#include "Cap_Touch_Module.h"

// Index of each module in HAL_Robot_Module::_modules. Keep in step with
// TOTAL_PERIPHERIALS in peripheral_config.h.
enum class Peripheral : uint8_t
{
    Current = 0,
    IMU = 1,
    TOF = 2,
    SDCard = 3,
    Battery = 4,
    CapTouch = 5,
};

// Who owns the USB serial port. The CLI and the Bottango driver both read and
// write it, so exactly one of them is live at a time.
enum class ControlMode : uint8_t
{
    Cli,
    Bottango,
};

// Display task: runs Display_Module::update(), which polls the GT911 and posts
// TouchEvents to display->touchQueue(). Separate from the UI task so touch
// latency doesn't depend on how long a frame takes to draw.
#define DISPLAY_TASK_STACK_BYTES 4096
#define DISPLAY_TASK_PRIORITY 2
#define DISPLAY_TASK_PERIOD_MS 10
#define DISPLAY_TASK_CORE 1
#define PERIPHERAL_WDT_PANIC 1 // 1 = reset the chip on timeout, 0 = only print the stuck task

class HAL_Robot_Module
{
public:
    // Decalare objects for display, servo, and CLI modules. These are the only modules that run in their own tasks. The other modules are reached through the typed accessors below (imu(), battery(), ...).
    Display_Module *display;
    Servo_Module *servo;
    CLI_Module *cli;
    Bottango_Module *bottango;

    // Switches who owns the serial port. Call from one task at a time (the UI).
    //   Bottango: mutes the CLI, then asks the Bottango task to start -- the
    //             servo bus is handed over by the driver (polling paused).
    //   Cli:      asks Bottango to stop, waits briefly for it, gives the port back.
    // Also ends by itself when the Bottango app sends "stop" or never connects.
    // Returns false if the requested mode can't be entered (Bottango disabled).
    bool set_mode(ControlMode mode);
    ControlMode mode() const { return _mode; }

    // The peripheral-task modules, for code outside the HAL (UI, app logic).
    // Use their public accessors (each takes the module's lock itself) -- never
    // call update(). peripheral() is the generic view (enabled()/initialized());
    // the typed accessors give the module's own functions. The modules always
    // exist, but are disabled when their ENABLE_* flag is 0.
    Universal_Module *peripheral(Peripheral p) const { return _modules[(uint8_t)p]; }
    Current_Module *current() const { return static_cast<Current_Module *>(module(Peripheral::Current)); }
    IMU_Module *imu() const { return static_cast<IMU_Module *>(module(Peripheral::IMU)); }
    TOF_Module *tof() const { return static_cast<TOF_Module *>(module(Peripheral::TOF)); }
    SDCard_Module *sdcard() const { return static_cast<SDCard_Module *>(module(Peripheral::SDCard)); }
    Battery_Module *battery() const { return static_cast<Battery_Module *>(module(Peripheral::Battery)); }
    Cap_Touch_Module *cap_touch() const { return static_cast<Cap_Touch_Module *>(module(Peripheral::CapTouch)); }

    HAL_Robot_Module();

    // One-time: pins, Wire/SPI, every enabled module's setup(), then starts
    // the peripheral task. Call from setup() only.
    void init();

    // Call from loop(). The peripherals run in their own task, so this only
    // yields; there is nothing to service here.
    void update();



private:
    static HAL_Robot_Module *_instance;
    // Owned by pointer, not by value: storing derived modules in a
    // Universal_Module array would slice them down to the base class.
    Universal_Module *_modules[TOTAL_PERIPHERIALS] = {}; // list of modules to add to CLI
    return_codes_t _module_ok[TOTAL_PERIPHERIALS] = {};  // result of each module's setup()

    Universal_Module *module(Peripheral p) const { return _modules[(uint8_t)p]; }

    bool expander_ok = false;
    bool display_ok = false;

    TaskHandle_t _peripheralTask = nullptr;
    TaskHandle_t _cliTask = nullptr;
    TaskHandle_t _servoTask = nullptr;
    TaskHandle_t _bottangoTask = nullptr;

    volatile ControlMode _mode = ControlMode::Cli;

    // Bottango task loop: never returns. Started by init().
    void bottango_update();
    static void s_bottangoTask(void *arg);

    // Gives the serial port back to the CLI. Lock-free and idempotent: also
    // called from the Bottango task (via the module's onStopped hook) when
    // Bottango mode ends by itself.
    void restore_cli_mode();
    static void s_bottangoStopped();
    TaskHandle_t _displayTask = nullptr;

    // Display task loop: never returns. Started by init().
    void display_update();
    static void s_displayTask(void *arg);

    // Servo task loop: never returns. Started by begin().
    void servo_update();
    static void s_servoTask(void *arg);

    void hardware_setup();
    // Task loop: never returns. Started by begin().
    void hardware_update();
    static void s_peripheralTask(void *arg);

    // CLI task loop: never returns. Started by begin().
    void cli_update();
    static void s_cliTask(void *arg);

#if ENABLE_BATTERY && ENABLE_CURRENT_SENSE
    // CurrentSourceFn is a plain, non-capturing `CurrentReadings(*)()` --
    // needs the same static-thunk treatment as the CLI callbacks.
    Battery_Module::CurrentReadings battery_current_source();
    static Battery_Module::CurrentReadings s_battery_current_source();
#endif
};
