#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "robot_defines.h"
#include "HAL_Robot_Module.h"
#include "Joint_Interface.h"

// Tread motors take a speed in the ST servo's units (steps/s); the stick range +-1000 is
// scaled to +-TREAD_MAX_SPEED.
#define TREAD_MAX_SPEED 3000
// Waist pivot travel either side of SC_SERVO_MID_DEFAULT, in calibrated units, and its speed.
#define WAIST_PIVOT_RANGE 300
#define WAIST_PIVOT_SPEED 750

#define DEADZONE 100
#define ARM_TRAVEL_X_MAX 5.40
#define ARM_TRAVEL_X_MIN 0.00
#define ARM_ROTATE_Z_MAX 160.0
#define ARM_ROTATE_Z_MIN -30.0
// #define RACK_TRAVEL_DISTANCE (14.0 * PI)  //mm
// #define RACK_DISTANCE_TO_DEG (360.0 / RACK_TRAVEL_DISTANCE)
#define RACK_DISTANCE_TO_DEG 8.185111

// Arms. Servo positions are in calibrated units; the arm geometry is in degrees, so
// SC_DEG_TO_SERVO converts (SC_RANGE_DEG is the travel of the full SC range; check it
// against the servo's datasheet). An arm's home pose is SC_SERVO_MID_DEFAULT on all three joints.
#define SC_RANGE_DEG 300.0f
#define SC_DEG_TO_SERVO ((SC_SERVO_MAX_DEFAULT - SC_SERVO_MIN_DEFAULT) / SC_RANGE_DEG)
#define ARM_EXTEND_TRAVEL 9       // rack distance units the extension and shoulder move apart
#define ARM_SPEED 750             // joint speed for arm moves
#define ARM_ROTATE_STEP_DEG 2     // arm rotation per cycle while the d-pad is held
#define ARM_RETRACT_ROTATE_MS 800 // time allowed for an arm to rotate home before it retracts

// A game controller laid out like an Xbox pad. Sticks are +-1000 (up / right positive),
// triggers (but_L2 / but_R2) 0..1000.
typedef struct
{
    bool dpad_up;
    bool dpad_left;
    bool dpad_right;
    bool dpad_down;
    bool but_A;
    bool but_B;
    bool but_X;
    bool but_Y;
    bool start;
    bool select;
    bool but_L1;
    int but_L2;
    bool but_L3;
    bool but_R1;
    int but_R2;
    bool but_R3;
    int joy_lx;
    int joy_ly;
    int joy_rx;
    int joy_ry;
    uint16_t speed;
} Master_Controller;

// Manual control of the robot from a controller: whatever owns a pad (the touch UI, a radio,
// the CLI) writes it with setInput(), and the robot task calls step() every period to turn
// it into tread speeds and joint targets.
//
//   Left stick   treads (ST wheel servos): x turns, y drives.
//   Right stick  waist pivots (SC servos).
//   R1 / L1      extend the right / left arm (release retracts: it rotates home, then pulls in).
//   R2 / L2      how far the arm moves in X (shoulder), 0..1000.
//   D-pad L / R  rotates the extended arms.
//
// Joint targets go through Joint_Interface::setJointTarget(), so limits and calibration
// apply; the treads are written to the servo module directly.
class Manual_Operation
{
public:
    Manual_Operation(HAL_Robot_Module &robot, Joint_Interface &joints);

    // Replaces the controller state. Any task.
    void setInput(const Master_Controller &in);
    // A consistent copy of the controller state. Any task.
    Master_Controller input() const;
    // All sticks, triggers and buttons released (the arms retract, the treads stop).
    void releaseAll();
    // Just the arm extend request (R1 + L1), leaving the rest of the pad as it is.
    void setArmsExtend(bool on);

    // One robot-task period: treads, waist pivots and arms from the controller state. Only
    // call when the joints are free (Joint_Interface::jointControlAllowed()).
    void step();
    // Stops the treads now (writes 0 if they were moving). Robot task.
    void stopTreads();

private:
    HAL_Robot_Module &_robot;
    Joint_Interface &_joints;
    mutable SemaphoreHandle_t _mutex;
    Master_Controller _in{};

    void controlTreads(const Master_Controller &in);
    void controlArms(const Master_Controller &in);

    // Last values sent by controlTreads(), so the bus is only written when they change.
    int _lastTreadL = 0, _lastTreadR = 0;
    // Start at mid, the idle stick position, so nothing is sent at boot: the pivots stay
    // where they are until the stick (or another target) moves them, instead of snapping
    // to mid + calibration at full speed.
    int _lastPivotL = SC_SERVO_MID_DEFAULT, _lastPivotR = SC_SERVO_MID_DEFAULT;

    // One arm: its three joint slots and the state of its extend / retract sequence.
    struct Arm
    {
        uint8_t extendSlot, shoulderSlot, rotateSlot;
        int dir;                  // rotation: +1 right arm, -1 left arm (mirrored joints)
        int extDir;               // extension and shoulder: the side of mid the extension moves to when
                                  // extending (the shoulder goes the other way)
        bool extend = false;      // wanted
        bool extended = false;    // sent
        int zDeg = 0;             // rotation wanted, degrees
        int xOff = 0, zOff = 0;   // wanted X (shoulder) and rotation, servo units
        int lastX = 0, lastZ = 0; // last sent
        uint8_t phase = 0;        // retract: 0 rotate home, 1 wait for it, 2 pull in
        uint32_t phaseAt = 0;
    };
    Arm _armR{SLOT_AER, SLOT_ASR, SLOT_ARR, 1, -1};
    Arm _armL{SLOT_AEL, SLOT_ASL, SLOT_ARL, -1, 1};
    void stepArm(Arm &a);
};
