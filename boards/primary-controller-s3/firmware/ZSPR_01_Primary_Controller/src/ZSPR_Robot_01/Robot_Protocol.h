#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "peripheral_config.h"
#include "robot_defines.h"
#include "HAL_Robot_Module.h"
#include "Calibration_Interface.h"
#include "Joint_Interface.h"
#include "Animation_Interface.h"
#include "Manual_Operation.h"

// Calibration moves every SC servo to SC_SERVO_MID_DEFAULT (the pose the horns are meant
// to be assembled in), then stores each servo's position read there as its calibration
// value: calibration = position read - SC_SERVO_MID_DEFAULT.
// Run timing (see Robot_Protocol::calibrationStart).
#define SERVO_CAL_COUNTDOWN_MS 3000 // pause between "Continue" and the first movement
#define SERVO_CAL_SPEED 100         // SC speed while moving to the reference pose (slow; default is 800)
#define SERVO_CAL_ACC 5
#define SERVO_CAL_TOLERANCE 8     // raw units from the reference that count as arrived
#define SERVO_CAL_SETTLE_MS 25000 // longest wait for the servos to reach the reference pose
#define SERVO_CAL_POLL_MS 250     // how often positions are checked while waiting

// SERVO_SLOT_NAME (slot names) is in robot_defines.h.
// Slots are 1-based (SLOT_ST_LEFT = 1). Slots 1 and 2 are the ST wheel servos. They are driven
// by wheel code, not joint control: configuration screens leave them out, and they have no
// calibration or limits.
static constexpr uint8_t SERVO_FIRST_CONFIGURABLE_SLOT = SLOT_FR; // first joint slot (3)
// Joint slots (SERVO_FIRST_CONFIGURABLE_SLOT..MAX_SERVO_NUM): those with calibration and limits.
static constexpr uint8_t SERVO_CAL_COUNT = MAX_SERVO_NUM - SERVO_FIRST_CONFIGURABLE_SLOT + 1;

// The drive code addresses servos by slot (SLOT_ST_LEFT, SLOT_ST_RIGHT, SLOT_FL, SLOT_FR in
// robot_defines.h); the servo module sends to each slot's servoData[].servoID.

// Joint limits live in Servo_Module, which enforces them on every position write (so Bottango
// and the CLI stay inside them too) and saves and loads them (ServoSave::MINS / MAXS).
// They start at the servo defaults, SC_SERVO_MIN_DEFAULT / SC_SERVO_MAX_DEFAULT, until a
// different range is stored.

// Robot control for the ZSPR-01: joint naming, joint limits, joint targets and animation
// playback, all in one task. The servo module moves and reads servos and owns calibration;
// this class decides where they should go. Driving the robot from a controller is
// Manual_Operation's job (the `manual` member); stored animations play through
// Animation_Interface.
//
// Positions in this class are CALIBRATED units: what Servo_Module::writePositionAt takes.
// The module adds the slot's calibration value to every position it writes, so a target
// sent through here is handed over as is: the module clamps it to the joint's limits.
//
// Joint targets: any task may call setJointTarget(); the robot task sends changed
// targets to the servos each period. Kinematics goes in Robot_Protocol::step(), which
// would turn a body-level goal into joint targets.
//
// Who drives the joints, per period: a running animation, else manual operation.
class Robot_Protocol : public Calibration_Interface, public Joint_Interface, public Animation_Interface
{
public:
    // True when begin() found that data in NVS and put it in the min / max arrays (at
    // least one usable entry). False means the default joint range is in use. Set once by
    // begin(); the boot screen reads them. (Calibration has its own flag,
    // calibration_loaded.)
    bool minimum_loaded = false;
    bool maximum_loaded = false;

    // Controller-driven control (treads, waist pivots, arms). Write its input with
    // manual.setInput(); it runs in the robot task when no animation is playing.
    Manual_Operation manual;

    Robot_Protocol(HAL_Robot_Module &robot);

    // Loads the stored servo IDs, calibration and limits, then starts the task. Call after the
    // servo module's setup().
    void begin();

    // --- names / table ---------------------------------------------------------
    static const char *slotName(uint8_t slot) { return slot >= 1 && slot <= MAX_SERVO_NUM ? SERVO_SLOT_NAME[slot - 1] : ""; }
    // A joint slot (3 and up) holding an SC-type servo that was found on the bus.
    bool calibratable(uint8_t slot) const;

    // --- servo calibration -----------------------------------------------------
    // Servo_Module holds each slot's calibration value and adds it to every position it
    // writes. Running a calibration and storing the values (NVS key servo_cal: one int16 per
    // slot, in slot order) is done here. Slots are Servo_Module slots (1-based).
    //
    // A run is stepped from the robot task, so callers never block:
    //   calibrationStart()    Warning (waits for calibrationContinue())
    //   calibrationContinue() Countdown -> Moving -> Settling -> Releasing -> Released
    //                         The SC servos go slowly to SC_SERVO_MID_DEFAULT and torque goes
    //                         off: set the horns by hand
    //   calibrationConfirm()  Finishing: torque on holding position, positions read,
    //                         calibration = read - SC_SERVO_MID_DEFAULT stored in NVS
    //                         -> Done, or Failed
    //   calibrationAbort()    torque back on, nothing stored
    //   calibrationReset()    Done/Failed -> Idle, after the caller has seen the result
    enum class CalState : uint8_t
    {
        Idle,
        Warning,   // nothing has moved; waiting for calibrationContinue()
        Countdown, // counting down to the first movement (abort still possible)
        Moving,    // sending each servo to the reference pose, one per step
        Settling,  // waiting for them to arrive
        Releasing, // torque off, one per step
        Released,  // torque is off, waiting for calibrationConfirm()
        Finishing, // torque on, reading positions, saving
        Done,      // values stored
        Failed     // a servo didn't answer or the save failed (torque is on)
    };

    // Which servos a run calibrates. The others are left alone (they keep their values).
    enum class CalGroup : uint8_t
    {
        All,      // every servo that can be calibrated
        Ears,     // SLOT_EAR, SLOT_EAL
        LeftArm,  // SLOT_AEL, SLOT_ASL, SLOT_ARL
        RightArm, // SLOT_AER, SLOT_ASR, SLOT_ARR
    };
    static const char *calibrationGroupName(CalGroup group);

    // True when begin() found stored values and applied them, or a value was saved since (the
    // boot screen shows it). False: every calibration value is the default, 0.
    bool calibration_loaded = false;

    // Servo module up and the Bottango driver not holding the bus.
    // ...and the group has at least one servo that can be calibrated.
    bool calibrationAvailable(CalGroup group = CalGroup::All) const;
    bool calibrationStart(CalGroup group = CalGroup::All);
    CalGroup calibrationGroup() const { return _calGroup; } // of the current / last run
    void calibrationContinue();
    void calibrationConfirm();
    void calibrationAbort();
    void calibrationReset();
    CalState calibrationState() const { return _cal; }
    bool calibrationActive() const override { return _cal != CalState::Idle && _cal != CalState::Done && _cal != CalState::Failed; }
    // Time left in Countdown, else 0.
    uint32_t calibrationCountdownMs() const;

    // Calibration_Interface (used by the CLI's servo_cal_* commands).
    bool calibrationLoaded() const override { return calibration_loaded; }
    int16_t calibrationValue(uint8_t slot) const override;
    bool setCalibration(uint8_t slot) override; // sets and stores
    bool clearCalibration() override;                          // zeroes and erases the stored copy

    bool saveCalibration();
    // Applies the stored table. False (all values stay 0) if nothing is stored.
    bool loadCalibration();

    // --- limits ----------------------------------------------------------------
    int16_t jointMin(uint8_t slot) const;
    int16_t jointMax(uint8_t slot) const;
    // Stores a new range for a joint slot (MIN_DEFAULT <= min < max <= MAX_DEFAULT). False if invalid or
    // the save failed.
    bool setJointLimits(uint8_t slot, int16_t minPos, int16_t maxPos);

    // --- limit capture ---------------------------------------------------------
    // For setting a joint's range by hand. limitCaptureBegin() turns every joint's torque
    // off so the horns move freely (and blocks joint targets);
    // limitCapture() records a joint's current position as its minimum or maximum in a
    // pending list; limitCaptureEnd(true) stores the pending list as the joint limits
    // (saved by Servo_Module) and puts torque back, each joint holding where it
    // is. Positions are calibrated units. A captured min above max is swapped, and a
    // joint whose min equals its max keeps its old limits.
    bool limitCaptureBegin();
    bool limitCaptureActive() const { return _freeMove; }
    bool limitCapture(uint8_t slot, bool isMax, int16_t *captured = nullptr); // false if the servo did not answer
    int16_t pendingMin(uint8_t slot) const;
    int16_t pendingMax(uint8_t slot) const;
    bool limitCaptureEnd(bool save);

    // --- joint control ---------------------------------------------------------
    // Queues a target for a joint slot, in calibrated units; it is clamped to the
    // joint's limits. Ignored while the servos are calibrating or in Bottango mode. speed 0 = default.
    bool setJointTarget(uint8_t slot, int16_t pos, uint16_t speed = 0) override;
    bool jointControlAllowed() const override { return controlAllowed(); }

    // --- animations (Animation_Interface) ---------------------------------------
    // Plays the Bottango-exported animations in animations/AnimationCommands_animations.h on
    // the joints. Each curve row is a cubic Bezier of one motor's movement (0..8192) over
    // time; the motor identifier is the servo's default bus ID (SERVO_SLOT_ID). Movement is
    // mapped onto the servo range 0..SC_SERVO_MAX_DEFAULT, the same as the Bottango driver
    // (pin = bus ID, PWM 0-1023), then goes through the joint limits and calibration.
    // Every period each joint is sent the curve's value a short look-ahead later (ANIM_LOOKAHEAD_MS)
    // together with the time to get there, so the SC servo's speed follows the curve timing.
    // Starting one stops the treads; manual operation resumes when it ends or is stopped.
    uint8_t animationCount() const override;
    const char *animationName(uint8_t index) const override;
    uint32_t animationDurationMs(uint8_t index, bool loop = false) const override;
    bool animationPlay(uint8_t index, bool loop = false) override;
    void animationStop() override;
    bool animationRunning() const override { return _animCur >= 0 || _animReq >= 0; }
    int animationCurrent() const override { return _animCur >= 0 ? _animCur : _animReq; }
    uint16_t animationProgress() const override { return _animProgress; }

private:
    HAL_Robot_Module &_robot;
    TaskHandle_t _task = nullptr;
    SemaphoreHandle_t _mutex;

    volatile bool _freeMove = false; // limit capture: torque off, hands off the servos
    int16_t _pendMin[SERVO_CAL_COUNT];
    int16_t _pendMax[SERVO_CAL_COUNT];

    int16_t _target[SERVO_CAL_COUNT] = {};
    uint16_t _targetSpeed[SERVO_CAL_COUNT] = {};
    uint16_t _dirty = 0; // bit n: joint slot n+SERVO_FIRST_CONFIGURABLE_SLOT has an unsent target

    // Calibration run state.
    volatile CalState _cal = CalState::Idle;
    volatile bool _abortRequested = false;
    CalState _calTraced = CalState::Idle; // last state reported by the trace
    CalGroup _calGroup = CalGroup::All;
    static bool groupHas(CalGroup group, uint8_t slot);
    uint8_t _calSlot = 0;
    uint32_t _calT0 = 0;
    uint32_t _calPoll = 0;
    uint8_t nextCalSlot(uint8_t from) const; // first calibratable slot at or after `from`, or past the last
    bool finishCalibration(bool store);
    void stepCalibration(); // one step per robot task period, so other tasks' bus traffic interleaves
    void traceCalState();

    void syncPending(); // pending limit list <- the limits Servo_Module holds
    uint8_t nextSlot(uint8_t from) const;
    bool controlAllowed() const;

    void run();  // task body, never returns
    void step(); // one period: procedures, then joint targets
    void sendTargets();
    static void s_task(void *arg);

    // Animation playback. Requests come from any task (under _mutex); the robot task owns the rest.
    volatile int _animReq = -1;     // start requested, -1 none
    volatile bool _animReqLoop = false;
    volatile bool _animStopReq = false;
    volatile int _animCur = -1;     // playing, -1 none
    volatile uint16_t _animProgress = 0;
    bool _animLoop = false;
    uint32_t _animT0 = 0;           // millis() at the start of the current pass
    uint32_t _animLen = 0;          // length of the pass, ms
    int16_t _animLast[SERVO_CAL_COUNT]; // last position sent per joint slot, -1 none
    void stepAnimation();           // robot task, once per period
    void endAnimation();
};
