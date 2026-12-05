#pragma once

#include <stdint.h>

// What a controller of the robot (manual operation, animation playback) needs from whoever
// owns the joints (Robot_Protocol). Lets Manual_Operation drive joints without including
// Robot_Protocol.h, which includes Manual_Operation.h.
//
// Slots are Servo_Module slots (1-based); positions are calibrated units.
class Joint_Interface
{
public:
    virtual ~Joint_Interface() = default;

    // Nothing else owns the servos right now (no Bottango, calibration or limit capture).
    virtual bool jointControlAllowed() const = 0;
    // Queues a target for a joint slot (clamped to its limits). speed 0 = default. False if
    // control is not allowed or the slot has no servo.
    virtual bool setJointTarget(uint8_t slot, int16_t pos, uint16_t speed = 0) = 0;
};
