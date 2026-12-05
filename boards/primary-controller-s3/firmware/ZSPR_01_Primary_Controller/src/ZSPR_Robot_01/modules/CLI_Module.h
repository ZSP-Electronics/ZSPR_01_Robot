#pragma once

#include <Arduino.h>
#include <cstring>
#include <esp_task_wdt.h>
#include "Universal_Module.h"
#include "SimpleCLI.h"
#include "peripheral_config.h"

// Property/command enums for the modules test_periph knows how to report on.
#include "Current_Module.h"
#include "Servo_Module.h"
#include "IMU_Module.h"
#include "TOF_Module.h"
#include "SDCard_Module.h"
#include "Battery_Module.h"
#include "Cap_Touch_Module.h"
#include "Display_Module.h"
#include "ZSPR_Trace.h"
#include "Calibration_Interface.h"
#include <esp_system.h>

// Typed serial command line. Runs in its own task and talks to every other
// module only through their public get/set/command (each locks per module), so
// it is safe alongside the peripheral task.
//
// Usage:
//     cli.addModule("tof", tof);      // before setup(): names become test_periph flags
//     cli.run_setup();
//     ... task loop: cli.run_update();
class CLI_Module : public Universal_Module
{
public:
    CLI_Module(bool enable, Stream *serial) : Universal_Module(enable), _cliSerial(serial)
    {
        instanceStorage() = this;
    }

    // Registers `module` under `name`, the flag test_periph accepts for it
    // ("test_periph tof"). Call before setup(). The module must outlive the CLI.
    bool addModule(const char *name, Universal_Module *module)
    {
        if (!name || !module || _moduleCount >= MAX_MODULES)
            return false;
        _registry[_moduleCount].name = name;
        _registry[_moduleCount].module = module;
        _moduleCount++;
        return true;
    }

    // The servo module the servo_cal_* commands read slots from. Call before setup().
    void setServo(Servo_Module *servo) { _servo = servo; }

    // Whoever owns calibration (Robot_Protocol): the servo_cal_* commands set, store and clear
    // values through it. Set once it exists; until then the commands say they are unavailable.
    void setCalibration(Calibration_Interface *cal) { _cal = cal; }

    return_codes_t setup() override
    {
        if (!_enabled)
            return ERROR;

        cli.setOnError(CLI_Module::errorCallback);
        cmdHelp = cli.addCommand("help", CLI_Module::helpCallback);
        cmdHelp.setDescription("Prints this help message");
        cmdHelp.addFlagArgument("-v");

        cmdPheriph_Test = cli.addCommand("test_periph/erials", CLI_Module::testPeriphCallback);
        cmdPheriph_Test.setDescription("Test peripherials in report or individually stream data");
        for (uint8_t i = 0; i < _moduleCount; i++)
        {
            cmdPheriph_Test.addFlagArgument(_registry[i].name);
        }

        cli.addCommand("ping", CLI_Module::pingCallback);

        cmdResetReason = cli.addCommand("reset_reason", CLI_Module::resetReasonCallback);
        cmdResetReason.setDescription("Why the controller last reset (power-on, watchdog, panic, ...)");

        cmdServoCalGet = cli.addCommand("servo_cal_get", CLI_Module::calGetCallback);
        cmdServoCalGet.setDescription("Show servo calibration values: servo_cal_get [slot]");
        cmdServoCalGet.addPositionalArgument("slot", "all");

        cmdServoCalSet = cli.addCommand("servo_cal_set", CLI_Module::calSetCallback);
        cmdServoCalSet.setDescription("Calibrate a servo from where its horn is now and save: servo_cal_set <slot>");
        cmdServoCalSet.addPositionalArgument("slot");

        cmdServoCalClear = cli.addCommand("servo_cal_clear", CLI_Module::calClearCallback);
        cmdServoCalClear.setDescription("Reset every servo calibration value to 0 and erase the saved copy");

        cmdTrace = cli.addCommand("trace", CLI_Module::traceCallback);
        cmdTrace.setDescription("Print robot events as they happen: trace <on|off|servo|arm|face|status>, join with + (servo+face)");
        cmdTrace.addPositionalArgument("what", "status");

        _initialized = true;
        return SUCCESS;
    }

    // Non-blocking: consumes whatever bytes are waiting, echoes them, and hands
    // each completed line to the parser.
    return_codes_t update() override
    {
        if (!_enabled || !_initialized)
            return ERROR;

        if (_paused)
        {
            _lineLen = 0; // drop any half-typed line
            _skipLF = false;
            ztrace::drain(nullptr); // the port is not ours: throw trace lines away
            return SUCCESS;
        }

        while (_cliSerial->available())
        {
            uint8_t b = (uint8_t)_cliSerial->read();

            if (_skipLF)
            {
                _skipLF = false;
                if (b == '\n') // second half of a CR LF pair
                    continue;
            }

            if (b == '\b' || b == 0x7F)
            {
                if (_lineLen > 0)
                {
                    _lineLen--;
                    _cliSerial->write((const uint8_t *)"\b \b", 3);
                }
                continue;
            }

            _cliSerial->write(b); // raw serial terminals don't echo for us

            if (b == '\r' || b == '\n')
            {
                if (b == '\r')
                {
                    _cliSerial->write('\n');
                    _skipLF = true;
                }
                if (_lineLen > 0)
                {
                    _line[_lineLen] = '\0';
                    cli.parse(_line, _lineLen);
                    _lineLen = 0;
                }
                continue;
            }

            if (_lineLen < CLI_LINE_LEN - 1)
                _line[_lineLen++] = (char)b;
        }
        ztrace::drain(_cliSerial); // events queued by the servo / arm / face code
        return SUCCESS;
    }

    // Hands the serial port to someone else (the Bottango driver). While paused
    // the CLI neither reads nor writes it, and a running test_periph stream
    // ends without printing. Lock-free on purpose: it is called from other
    // tasks while update() may be inside a long stream holding the module lock.
    void pause(bool p) { _paused = p; }
    bool paused() const { return _paused; }

protected:
    void flushSerial()
    {
        while (_cliSerial->available())
            _cliSerial->read();
    }

    void drainSerialAndStop()
    {
        while (_cliSerial->available())
            _cliSerial->read();
        _cliSerial->println("> [stream] stopped");
    }

    static void errorCallback(cmd_error *errorPtr)
    {
        CLI_Module *instance = instanceStorage();
        if (!instance || !instance->_cliSerial)
        {
            return;
        }

        CommandError e(errorPtr);

        instance->_cliSerial->println("> ERROR: " + e.toString());

        if (e.hasCommand())
        {
            instance->_cliSerial->println("> Did you mean? " + e.getCommand().toString());
        }
        else
        {
            String list = instance->cli.toString();
            list.replace("\r\n", "\r\n> ");
            instance->_cliSerial->println("> " + list);
        }
    }

    static void helpCallback(cmd *cmdPtr)
    {
        CLI_Module *instance = instanceStorage();
        if (!instance || !instance->_cliSerial)
        {
            return;
        }

        Command cmd(cmdPtr);
        Argument argVer = cmd.getArgument("-v");
        bool _version = argVer.isSet();

        if (_version)
        {
            instance->_cliSerial->println("> ZSPR Controller Version: " + String(ZSPR_CONTROLLER_VERSION));
        }
        else
        {
            instance->_cliSerial->println("> Commands:");
            String list = instance->cli.toString();
            list.replace("\r\n", "\r\n> ");
            instance->_cliSerial->println("> " + list);
        }
    }

    static void resetReasonCallback(cmd *cmdPtr)
    {
        (void)cmdPtr;
        CLI_Module *instance = instanceStorage();
        if (!instance || !instance->_cliSerial)
        {
            return;
        }

        const esp_reset_reason_t r = esp_reset_reason();
        const char *text;
        switch (r)
        {
        case ESP_RST_POWERON:   text = "power-on"; break;
        case ESP_RST_EXT:       text = "external reset pin"; break;
        case ESP_RST_SW:        text = "software reset (esp_restart)"; break;
        case ESP_RST_PANIC:     text = "panic (crash or abort)"; break;
        case ESP_RST_INT_WDT:   text = "interrupt watchdog"; break;
        case ESP_RST_TASK_WDT:  text = "task watchdog"; break;
        case ESP_RST_WDT:       text = "other watchdog"; break;
        case ESP_RST_DEEPSLEEP: text = "wake from deep sleep"; break;
        case ESP_RST_BROWNOUT:  text = "brownout"; break;
        case ESP_RST_USB:       text = "USB (serial DTR/RTS or host reset)"; break;
        case ESP_RST_SDIO:      text = "SDIO"; break;
        default:                text = "unknown"; break;
        }
        instance->_cliSerial->printf("> reset reason: %s (%d)\r\n", text, (int)r);
    }

    static void pingCallback(cmd *cmdPtr)
    {
        CLI_Module *instance = instanceStorage();
        if (!instance || !instance->_cliSerial)
        {
            return;
        }

        instance->_cliSerial->println("> pong");
    }

    // ------------------------------------------------------------------
    // cal_get / cal_set: the calibration value added to every position written to a servo
    // (Servo_Module). A slot is an index into the servo table.
    // ------------------------------------------------------------------
    static bool parseInt(const String &text, long &out)
    {
        char *end = nullptr;
        out = strtol(text.c_str(), &end, 10);
        return end != text.c_str() && *end == '\0';
    }

    static void calGetCallback(cmd *cmdPtr)
    {
        CLI_Module *self = instanceStorage();
        if (!self || !self->_cliSerial)
            return;
        Command cmd(cmdPtr);
        self->calGet(cmd.getArgument("slot").getValue());
    }

    static void calSetCallback(cmd *cmdPtr)
    {
        CLI_Module *self = instanceStorage();
        if (!self || !self->_cliSerial)
            return;
        Command cmd(cmdPtr);
        self->calSet(cmd.getArgument("slot").getValue());
    }

    static void calClearCallback(cmd *cmdPtr)
    {
        (void)cmdPtr;
        CLI_Module *self = instanceStorage();
        if (!self || !self->_cliSerial)
            return;
        self->calClear();
    }

    void calClear()
    {
        if (!_cal)
        {
            _cliSerial->println("> [cal] calibration unavailable");
            return;
        }
        if (_cal->calibrationActive())
        {
            _cliSerial->println("> [cal] a calibration is running");
            return;
        }
        if (_cal->clearCalibration())
            _cliSerial->println("> [cal] cleared, all values are 0");
        else
            _cliSerial->println("> [cal] values zeroed, but erasing the saved copy failed");
    }

    // Slots are Servo_Module slots, 1-based.
    void calPrintSlot(uint8_t slot)
    {
        const int type = _servo->servoTypeAt(slot);
        const char *kind = type == SCSERVOTYPE ? "SC" : (type == STSERVOTYPE ? "ST" : "none");
        _cliSerial->printf("> [cal] slot=%u id=%d type=%s calibration=%d\r\n", slot, _servo->servoIdAt(slot), kind,
                           _cal->calibrationValue(slot));
    }

    void calGet(const String &slotText)
    {
        if (!_servo || !_servo->initialized() || !_cal)
        {
            _cliSerial->println("> [cal] servo module unavailable");
            return;
        }
        const int count = _servo->numberOfServos();
        if (slotText == "all")
        {
            for (int i = 1; i <= count; i++)
                calPrintSlot((uint8_t)i);
            _cliSerial->printf("> [cal] %s\r\n", _cal->calibrationLoaded() ? "loaded from memory" : "defaults (not saved yet)");
            return;
        }
        long slot;
        if (!parseInt(slotText, slot) || slot < 1 || slot > count)
        {
            _cliSerial->printf("> [cal] slot must be 1..%d or omitted\r\n", count);
            return;
        }
        calPrintSlot((uint8_t)slot);
    }

    // The servo's value becomes its position now minus the reference pose, so the horn has to
    // be on the reference pose first (torque off and set by hand, or after a calibration run).
    void calSet(const String &slotText)
    {
        if (!_servo || !_servo->initialized() || !_cal)
        {
            _cliSerial->println("> [cal] servo module unavailable");
            return;
        }
        const int count = _servo->numberOfServos();
        long slot;
        if (!parseInt(slotText, slot) || slot < 1 || slot > count)
        {
            _cliSerial->printf("> [cal] slot must be 1..%d\r\n", count);
            return;
        }
        if (!_servo->calibratable((uint8_t)slot))
        {
            _cliSerial->println("> [cal] slot has no servo that can be calibrated");
            return;
        }
        if (_cal->calibrationActive())
        {
            _cliSerial->println("> [cal] a calibration is running");
            return;
        }
        if (_cal->setCalibration((uint8_t)slot))
            _cliSerial->println("> [cal] saved");
        else
            _cliSerial->println("> [cal] set, but saving failed");
        calPrintSlot((uint8_t)slot);
    }

    // ------------------------------------------------------------------
    // trace: print what the robot does (servo writes / limits / calibration, arm extend and
    // retract, face expression / colour / shape changes), one line per change. Off at boot;
    // only this command turns it on or off.
    // ------------------------------------------------------------------
    static void traceCallback(cmd *cmdPtr)
    {
        CLI_Module *self = instanceStorage();
        if (!self || !self->_cliSerial)
            return;
        Command cmd(cmdPtr);
        self->traceCmd(cmd.getArgument("what").getValue());
    }

    void tracePrintState()
    {
        const uint8_t m = ztrace::mask();
        if (!m)
        {
            _cliSerial->println("> [trace] OFF");
            return;
        }
        _cliSerial->printf("> [trace] ON:%s%s%s (changes only; 'trace off' to stop)\r\n", (m & ztrace::SERVO) ? " servo" : "",
                           (m & ztrace::ARM) ? " arm" : "", (m & ztrace::FACE) ? " face" : "");
    }

    void traceCmd(const String &arg)
    {
        String a = arg;
        a.trim();
        a.toLowerCase();
        a.replace(',', '+');

        if (a == "status")
        {
            tracePrintState();
            return;
        }
        if (a == "off")
        {
            ztrace::setMask(0);
            tracePrintState();
            return;
        }

        uint8_t m = 0;
        int start = 0;
        while (start <= (int)a.length())
        {
            int end = a.indexOf('+', start);
            if (end < 0)
                end = a.length();
            const String tok = a.substring(start, end);
            start = end + 1;
            if (tok == "on" || tok == "all")
                m |= ztrace::ALL;
            else if (tok == "servo" || tok == "servos")
                m |= ztrace::SERVO;
            else if (tok == "arm" || tok == "arms")
                m |= ztrace::ARM;
            else if (tok == "face")
                m |= ztrace::FACE;
            else
            {
                _cliSerial->println("> [trace] usage: trace <on|off|servo|arm|face|status>, join with + (e.g. servo+face)");
                return;
            }
        }
        ztrace::setMask(m);
        tracePrintState();
    }

    static void testPeriphCallback(cmd *cmdPtr)
    {
        CLI_Module *self = instanceStorage();
        if (!self || !self->_cliSerial)
        {
            return;
        }

        Command cmd(cmdPtr);
        self->runTestPeriph(cmd);
    }

    // ------------------------------------------------------------------
    // test_periph
    // ------------------------------------------------------------------
    struct Entry
    {
        const char *name = nullptr;
        Universal_Module *module = nullptr;
    };

    using ReportFn = void (*)(CLI_Module &, Universal_Module &);
    struct Reporter
    {
        const char *name;
        ReportFn fn;
        uint16_t periodMs; // stream rate
    };

    static const Reporter *reporterFor(const char *name)
    {
        static const Reporter table[] = {
            {"current", &CLI_Module::reportCurrent, 200},
            {"servo", &CLI_Module::reportServo, 200},
            {"tof", &CLI_Module::reportTof, 100},
            {"imu", &CLI_Module::reportImu, 150},
            {"touch", &CLI_Module::reportCapTouch, 100},
            {"gt911", &CLI_Module::reportGt911, 20}, // display's touch controller; fast so taps aren't missed
            {"sdcard", &CLI_Module::reportSd, 500},
            {"battery", &CLI_Module::reportBattery, 250},
        };
        for (const Reporter &r : table)
        {
            if (strcmp(r.name, name) == 0)
                return &r;
        }
        return nullptr;
    }

    void runTestPeriph(Command &cmd)
    {
        const Entry *selected = nullptr;
        uint8_t count = 0;
        for (uint8_t i = 0; i < _moduleCount; i++)
        {
            if (cmd.getArgument(_registry[i].name).isSet())
            {
                selected = &_registry[i];
                count++;
            }
        }

        if (count > 1)
        {
            _cliSerial->println("> [WARNING] Test only one peripherial at a time");
        }
        else if (count == 1)
        {
            streamModule(*selected);
        }
        else
        {
            selfCheck();
        }
    }

    // Reports one module until a byte arrives on the serial port.
    void streamModule(const Entry &e)
    {
        const Reporter *r = reporterFor(e.name);
        if (!r)
        {
            _cliSerial->printf("> [%s] no test available\r\n", e.name);
            return;
        }
        if (!e.module->enabled())
        {
            _cliSerial->printf("> [%s] disabled\r\n", e.name);
            return;
        }

        _cliSerial->printf("> [%s] streaming, send any byte to stop\r\n", e.name);
        flushSerial();
        _streaming = true;
        _gtSeen = false;
        while (!_paused && !_cliSerial->available())
        {
            r->fn(*this, *e.module);
            ztrace::drain(_cliSerial); // keep trace lines flowing while this loop holds the CLI task
            esp_task_wdt_reset();      // streaming blocks inside the CLI task; keep it fed
            vTaskDelay(pdMS_TO_TICKS(r->periodMs));
        }
        _streaming = false;
        if (_paused)
            return; // the port now belongs to someone else: don't read or print
        drainSerialAndStop();
    }

    // One report from every enabled module that has one.
    void selfCheck()
    {
        _cliSerial->println("\n===== TEST self-check =====");
        for (uint8_t i = 0; i < _moduleCount; i++)
        {
            const Reporter *r = reporterFor(_registry[i].name);
            if (r && _registry[i].module->enabled())
            {
                r->fn(*this, *_registry[i].module);
            }
        }
        _cliSerial->println("============================\n");
    }

    // ------------------------------------------------------------------
    // Reporters: read through each module's public accessors. A module that
    // isn't initialised (or has no value yet) is shown as "unavailable".
    // The registry holds Universal_Module pointers; reporterFor() pairs each
    // name with the type HAL_Robot_Module registered under it, so the
    // static_casts below are safe.
    // ------------------------------------------------------------------
    static void reportCurrent(CLI_Module &c, Universal_Module &m)
    {
        Current_Module &cur = static_cast<Current_Module &>(m);
        if (!cur.initialized())
        {
            c._cliSerial->println("> [current] unavailable");
            return;
        }
        c._cliSerial->printf("> [SYS]   bus=%ldmV current=%ldmA power=%ldmW\t\t[MTR] bus=%ldmV current=%ldmA power=%ldmW\r\n",
                             (long)cur.get_sys_voltage_mV(), (long)cur.get_sys_current_mA(), (long)cur.get_sys_power_mW(),
                             (long)cur.get_motor_voltage_mV(), (long)cur.get_motor_current_mA(), (long)cur.get_motor_power_mW());
    }

    static void reportServo(CLI_Module &c, Universal_Module &m)
    {
        Servo_Module &servo = static_cast<Servo_Module &>(m);
        if (!servo.initialized())
        {
            c._cliSerial->println("> [servo] unavailable");
            return;
        }
        const uint8_t found = servo.get_found_servos();
        if (found == 0)
        {
            c._cliSerial->println("> [servo] no servos found");
            return;
        }

        for (uint8_t i = 0; i < found; i++)
        {
            const int id = servo.get_found_servo_id(i);
            if (id < 0)
                continue;

            Servo_Module::Feedback fb;
            if (servo.get_feedback((uint8_t)id, fb))
            {
                c._cliSerial->printf("> [servo %d] pos=%ld speed=%ld load=%ld voltage=%ld current=%ld temp=%ld\r\n",
                                     id, (long)fb.pos, (long)fb.speed, (long)fb.load, (long)fb.voltage, (long)fb.current, (long)fb.temp);
            }
            else
            {
                c._cliSerial->printf("> [servo %d] no response\r\n", id);
            }
        }
    }

    static void reportTof(CLI_Module &c, Universal_Module &m)
    {
        TOF_Module &tof = static_cast<TOF_Module &>(m);
        if (!tof.is_data_ready())
        {
            c._cliSerial->println("> [tof] waiting for data...");
            return;
        }

        // The frame is the module's own buffer: hold its lock while we read it so
        // update() can't overwrite it mid-print.
        Universal_Module::DataLock lock(tof);
        const int zones = tof.get_resolution();
        const VL53L8CX_ResultsData &frame = tof.get_results();

        c._cliSerial->print("> [tof] mm:");
        for (int z = 0; z < zones; z++)
        {
            c._cliSerial->printf(" %4ld", (long)frame.distance_mm[z * VL53L8CX_NB_TARGET_PER_ZONE]);
        }
        c._cliSerial->println();
    }

    static void reportImu(CLI_Module &c, Universal_Module &m)
    {
        IMU_Module &imu = static_cast<IMU_Module &>(m);
        float a[3], g[3], mg[3];
        bool aOk, gOk, mOk, hOk;
        float heading;

        // One lock around the whole snapshot so all the values are from the
        // same update().
        {
            Universal_Module::DataLock lock(imu);
            imu.get_accel(a[0], a[1], a[2]);
            imu.get_gyro(g[0], g[1], g[2]);
            imu.get_mag(mg[0], mg[1], mg[2]);
            aOk = imu.is_accel_ok();
            gOk = imu.is_gyro_ok();
            mOk = imu.is_mag_ok();
            hOk = imu.is_heading_ok();
            heading = imu.get_heading();
        }

        c._cliSerial->printf("> [imu raw] accel(g)=%.2f,%.2f,%.2f%s gyro(dps)=%.2f,%.2f,%.2f%s mag(uT)=%.1f,%.1f,%.1f%s\r\n",
                             a[0], a[1], a[2], aOk ? "" : "(stale)",
                             g[0], g[1], g[2], gOk ? "" : "(stale)",
                             mg[0], mg[1], mg[2], mOk ? "" : "(stale)");
        if (hOk)
            c._cliSerial->printf("> [imu filtered] heading=%.1fdeg\r\n", heading);
        else
            c._cliSerial->println("> [imu filtered] heading=unavailable");
    }

    static void reportCapTouch(CLI_Module &c, Universal_Module &m)
    {
        Cap_Touch_Module &touch = static_cast<Cap_Touch_Module &>(m);
        if (!touch.initialized())
        {
            c._cliSerial->println("> [touch] unavailable");
            return;
        }
        const unsigned long mask = touch.get_touched_mask();
        c._cliSerial->printf("> [touch] keys=0x%02lX%s\r\n", mask, mask ? " (touched)" : "");
    }

    // GT911 on the display, up to 5 fingers. One line per report; each contact
    // after the count is its own tab-separated field:
    //   > [gt911] touches=2<TAB>#0 id=3 x=120 y=300<TAB>#1 id=5 x=40 y=90
    // One-shot (self-check): current state. Streaming: prints only when the set
    // of contacts or any position changes. Reads the display's cached state; the
    // UI task owns the touch event queue, so this doesn't steal events.
    static void reportGt911(CLI_Module &c, Universal_Module &m)
    {
#if ENABLE_GT911_TOUCH
        Display_Module &display = static_cast<Display_Module &>(m);
        if (!display.initialized())
        {
            c._cliSerial->println("> [gt911] unavailable (display not initialised)");
            return;
        }
        if (!display.touchReady())
        {
            c._cliSerial->println("> [gt911] controller not found (check I2C address, reset and IRQ lines)");
            return;
        }

        // All the fingers from one snapshot, so a finger lifting mid-read can't
        // leave the list half old and half new.
        Display_Module::TouchContact contacts[DISPLAY_MAX_TOUCH_POINTS];
        int32_t n = display.getTouchPoints(contacts, DISPLAY_MAX_TOUCH_POINTS);
        GtContact now[DISPLAY_MAX_TOUCH_POINTS];
        for (int32_t i = 0; i < n; i++)
            now[i] = {contacts[i].id, contacts[i].x, contacts[i].y};

        if (c._streaming)
        {
            bool same = c._gtSeen && n == c._gtN;
            for (int32_t i = 0; same && i < n; i++)
            {
                same = now[i].id == c._gtPts[i].id && now[i].x == c._gtPts[i].x && now[i].y == c._gtPts[i].y;
            }
            if (same)
                return;

            bool released = c._gtSeen && n == 0 && c._gtN > 0;
            c._gtSeen = true;
            c._gtN = (uint8_t)n;
            for (int32_t i = 0; i < n; i++)
                c._gtPts[i] = now[i];

            if (n == 0)
            {
                c._cliSerial->println(released ? "> [gt911] touches=0 (released)" : "> [gt911] ready, touch the screen");
                return;
            }
        }
        else if (n == 0)
        {
            c._cliSerial->println("> [gt911] ready, no touch");
            return;
        }

        c._cliSerial->printf("> [gt911] touches=%ld", (long)n);
        for (int32_t i = 0; i < n; i++)
        {
            c._cliSerial->printf("\t#%ld id=%ld x=%ld y=%ld", (long)i, (long)now[i].id, (long)now[i].x, (long)now[i].y);
        }
        c._cliSerial->print("\r\n");
#else
        (void)m;
        c._cliSerial->println("> [gt911] unavailable (touch disabled)");
#endif
    }

    static void reportSd(CLI_Module &c, Universal_Module &m)
    {
        SDCard_Module &sd = static_cast<SDCard_Module &>(m);
        const bool mounted = sd.is_mounted();
        const bool detect = sd.get_card_detect_raw();

        if (!mounted)
        {
            c._cliSerial->printf("> [sdcard] not mounted (init failed or no card) detect_pin=%s\r\n", detect ? "HIGH" : "LOW");
            return;
        }

        c._cliSerial->printf("> [sdcard] mounted fatType=%u totalKB=%lu freeKB=%lu detect_pin=%s\r\n",
                             (unsigned)sd.fat_type(), (unsigned long)sd.total_space_kb(), (unsigned long)sd.free_space_kb(),
                             detect ? "HIGH" : "LOW");
    }

    static void reportBattery(CLI_Module &c, Universal_Module &m)
    {
        Battery_Module &bat = static_cast<Battery_Module &>(m);

        // The voltage comes back asynchronously: ask once a second, show the
        // last answer.
        uint32_t now = millis();
        if (now - c._lastVoltReqMs >= 1000)
        {
            c._lastVoltReqMs = now;
            bat.command(BatteryAction::RequestVoltage);
        }

        c._cliSerial->printf("> [battery] link=%s pingFails=%u pushSuspended=%s",
                             bat.is_link_up() ? "UP" : "DOWN", (unsigned)bat.get_consecutive_ping_failures(),
                             bat.current_push_suspended() ? "yes" : "no");

        if (bat.has_battery_voltage())
            c._cliSerial->printf(" voltage=%.2fV\r\n", bat.get_battery_voltage_mV() / 1000.0f);
        else
            c._cliSerial->println(" voltage=unavailable");
    }

private:
    static CLI_Module *&instanceStorage()
    {
        static CLI_Module *instance = nullptr;
        return instance;
    }

    static constexpr uint8_t MAX_MODULES = 12;
    static constexpr size_t CLI_LINE_LEN = 128;

    Entry _registry[MAX_MODULES];
    uint8_t _moduleCount = 0;

    char _line[CLI_LINE_LEN];
    size_t _lineLen = 0;
    bool _skipLF = false;
    volatile bool _paused = false;

    // reportGt911 state: only meaningful while a stream is running
    struct GtContact
    {
        int32_t id = 0, x = 0, y = 0;
    };
    bool _streaming = false;
    bool _gtSeen = false;
    uint8_t _gtN = 0;
    GtContact _gtPts[DISPLAY_MAX_TOUCH_POINTS];
    uint32_t _lastVoltReqMs = 0;

    SimpleCLI cli;
    Stream *_cliSerial = &Serial;

    Command cmdHelp;
    Command cmdPheriph_Test;
    Command cmdResetReason;
    Command cmdServoCalGet;
    Command cmdServoCalSet;
    Command cmdServoCalClear;
    Command cmdTrace;
    Servo_Module *_servo = nullptr;
    Calibration_Interface *_cal = nullptr;
};
