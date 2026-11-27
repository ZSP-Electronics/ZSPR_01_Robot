#include "ZSPR_Bottango_Driver.h"

// listed here so the library finder links these libraries to this one (Servo_Module.h is outside lib/)
#include <SCServo.h>
#include <Wire.h> // board_io.h -> KTS1622.h needs it; the finder only adds framework libs named here
#include <SPI.h>
#include "Servo_Module.h"

// BasicCommands::reboot(bool), reached through the linker's --wrap (scripts/zspr_bottango.py), so
// the library itself stays unmodified. BottangoCore::stop() calls reboot(false) after the app
// sends "stop" (Callbacks::onThisControllerStopped has already run): here that must leave
// Bottango mode, not reset the robot. Calls that ask for a reboot to apply a setting
// (forceSendReady) still reboot.
extern "C" void __real__ZN13BasicCommands6rebootEb(bool forceSendReady);
extern "C" void __wrap__ZN13BasicCommands6rebootEb(bool forceSendReady)
{
    if (forceSendReady)
    {
        __real__ZN13BasicCommands6rebootEb(forceSendReady);
    }
    // else: a stop; ZSPR_BottangoDriver::hostStopped() is already set, Bottango_Module leaves.
}

ZSPR_BottangoDriver &ZSPR_BottangoDriver::instance()
{
    static ZSPR_BottangoDriver driver;
    return driver;
}

void ZSPR_BottangoDriver::begin(Servo_Module &bus, int signalOffset)
{
    _signalOffset = signalOffset;
    _hostStopped = false;

    if (_bus == &bus)
    {
        return;
    }

    // Order matters: stop the servo task's polling first so nothing queues ahead
    // of the first animation write, then drop the reply waits.
    bus.pausePolling(true);
    bus.setAckWait(false);
    _bus = &bus;
}

void ZSPR_BottangoDriver::end()
{
    if (_bus == nullptr)
    {
        return;
    }

    Servo_Module *bus = _bus;
    _bus = nullptr; // writes become no-ops before the bus is handed back

    // Servos Bottango turned off go back to the robot with torque on, as every other mode
    // expects (position writes do not turn torque back on).
    for (int id = 0; id < 256; id++)
    {
        if (_released[id])
        {
            bus->servoTorque((uint8_t)id, true);
            _released[id] = false;
        }
    }

    bus->setAckWait(true);
    bus->pausePolling(false);
}

void ZSPR_BottangoDriver::servoRelease(uint8_t id)
{
    Servo_Module *bus = _bus;
    if (bus == nullptr)
    {
        return;
    }

    if (bus->servoTorque(id, false) > 0)
    {
        _released[id] = true;
    }
}

void ZSPR_BottangoDriver::servoWrite(uint8_t id, int signal)
{
    Servo_Module *bus = _bus;
    if (bus == nullptr)
    {
        return;
    }

    if (_released[id])
    {
        // Bottango is moving a servo it had turned off: torque back on first.
        bus->servoTorque(id, true);
        _released[id] = false;
    }

    int position = constrain(signal - _signalOffset, SC_SERVO_MIN_DEFAULT, SC_SERVO_MAX_DEFAULT);
    // Servo_Module clamps the position to the servo's joint limits, then adds its
    // calibration value. time = 0,
    // speed = 0: move at full speed, Bottango's curves provide the pacing
    bus->writePosition(id, position, 0, 0);
}
