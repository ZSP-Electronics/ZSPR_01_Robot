#pragma once

#include <stdint.h>

// What the CLI needs from whoever owns servo calibration (Robot_Protocol). A header of its own
// because CLI_Module.h is included by HAL_Robot_Module.h, which Robot_Protocol.h includes: the
// CLI cannot name Robot_Protocol, but it can hold one of these.
//
// Slots are Servo_Module slots (1-based).
class Calibration_Interface
{
public:
    virtual ~Calibration_Interface() = default;

    // A calibration run is in progress (the servos are moving or released).
    virtual bool calibrationActive() const = 0;
    // True when stored values were found at boot or saved since.
    virtual bool calibrationLoaded() const = 0;
    // The value added to positions written to a slot.
    virtual int16_t calibrationValue(uint8_t slot) const = 0;
    // Sets a slot's value and stores the table. False if the save failed.
    virtual bool setCalibration(uint8_t slot) = 0;
    // Zeroes every value and erases the stored copy. False if the erase failed.
    virtual bool clearCalibration() = 0;
};
