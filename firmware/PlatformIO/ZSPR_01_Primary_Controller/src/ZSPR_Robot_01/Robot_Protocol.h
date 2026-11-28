#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "peripheral_config.h"
#include "robot_defines.h"
#include "HAL_Robot_Module.h"
#include "Calibration_Interface.h"

// =============================================================================================
// CONTROLLER MAPPING
//
// Any task or driver may write cInput (a Master_Controller): the Controller app, a radio, the CLI.
// Each robot task period:
//
//   cInput --mapController()--> _cmd (RobotCommand) --> controlTreads()  treads, waist pivots
//                                                   --> controlArms()    stepArm(): both arms
//                                                   --> controlEars()    both ears
//
// Only mapController() reads cInput, so the layout is decided in one place (Robot_Protocol.cpp).
// Sticks are -1000..1000 with the deadzone DEADZONE removed (up is positive); triggers are 0..1000.
// Joint moves go through setJointTarget(), so joint limits and calibration apply.
//
// Modes: Drive -> Arms -> Ears -> Drive. The mode decides what the sticks do.
//
// | Mode  | Input                | Action                                    | Goes to / range                                |
// |-------|----------------------|-------------------------------------------|------------------------------------------------|
// | All   | Start (press)        | Next mode                                 | setDriveMode()                                 |
// | All   | Select (press)       | Previous mode                             | setDriveMode()                                 |
// | All   | L2 (analog)          | Left tread forward                        | writeWheelAt(SLOT_ST_LEFT), +-TREAD_MAX_SPEED  |
// | All   | R2 (analog)          | Right tread forward (mirrored, negated)   | writeWheelAt(SLOT_ST_RIGHT)                    |
// | All   | Y (held)             | Reverse L2 / R2 (treads go backward)      | negates the L2 / R2 tread commands             |
// | Drive | Left stick up/down   | Drive both treads forward / back          | writeWheelAt (L2 / R2 override this)           |
// | Drive | Left stick left/right| Turn: left = fwd + turn, right = fwd - turn | writeWheelAt                                 |
// | Drive | Right stick left/right | Waist pivots tilt together (turn)       | setJointTarget(SLOT_FL, SLOT_FR), WAIST_PIVOT_RANGE |
// | Drive | Right stick up/down  | Waist pivots lean forward / back          | setJointTarget(SLOT_FL, SLOT_FR); released = level |
// | Arms  | L1 (press)           | Toggle left arm out / in                  | stepArm: SLOT_AEL, SLOT_ASL, SLOT_ARL          |
// | Arms  | R1 (press)           | Toggle right arm out / in                 | stepArm: SLOT_AER, SLOT_ASR, SLOT_ARR          |
// | Arms  | Left stick up/down   | Left arm X (shoulder), while out          | 0..ARM_TRAVEL_X_MAX, ARM_X_STEP per period     |
// | Arms  | Left stick left/right| Left arm rotation, while out              | ARM_ROTATE_Z_MIN..MAX deg, ARM_ROTATE_STEP_DEG |
// | Arms  | Right stick up/down  | Right arm X (shoulder), while out         | same as the left arm                           |
// | Arms  | Right stick left/right | Right arm rotation, while out           | same as the left arm                           |
// | Ears  | Left stick up/down   | Left ear up / down                        | setJointTarget(SLOT_EAL), EAR_STEP, EAR_SPEED  |
// | Ears  | Right stick up/down  | Right ear up / down                       | setJointTarget(SLOT_EAR), EAR_STEP, EAR_SPEED  |
//
// Out = extension and shoulder move apart (ARM_EXTEND_TRAVEL). In = rotate home, wait
// ARM_RETRACT_ROTATE_MS, then pull in. Code can extend or retract both arms with setArmsExtend().
// Arm X, arm rotation and the ears move at a rate and hold where they are when released. An
// ear's target starts from where the servo is the first time it is moved. In Arms and Ears
// modes the waist returns to level.
//
// Not used (free for new actions): A, B, X, d-pad up / down / left / right, L3, R3, speed.
//
// returnToDefault() (the Controller app's Home button): treads stopped, waist level, both arms
// retracted, ears centred (SC_SERVO_MID_DEFAULT), Drive mode.
// =============================================================================================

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
#define ARM_EXTEND_TRAVEL 9      // rack distance units the extension and shoulder move apart
#define ARM_SPEED 750            // joint speed for arm moves
#define ARM_ROTATE_STEP_DEG 2    // arm rotation per cycle while the d-pad is held
#define ARM_RETRACT_ROTATE_MS 800 // time allowed for an arm to rotate home before it retracts
#define ARM_X_STEP 12.0f         // arm X (0..1000) moved per robot period at full stick
// Ears: one joint each. At full stick the target moves EAR_STEP calibrated units per robot period.
#define EAR_STEP 6.0f
#define EAR_SPEED 750            // joint speed for ear moves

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
    bool but_L1;    //LB
    int but_L2;     //LT    Range: (analog 0..1000)
    bool but_L3;    //LS
    bool but_R1;    //RB
    int but_R2;     //RT    Range: (analog 0..1000)
    bool but_R3;    //RS
    int joy_lx;     // Range: -1000 .. +1000
    int joy_ly;     // Range: -1000 .. +1000
    int joy_rx;     // Range: -1000 .. +1000
    int joy_ry;     // Range: -1000 .. +1000
    uint16_t speed;
} Master_Controller;

// Joint limits live in Servo_Module, which enforces them on every position write (so Bottango
// and the CLI stay inside them too) and saves and loads them (ServoSave::MINS / MAXS).
// They start at the servo defaults, SC_SERVO_MIN_DEFAULT / SC_SERVO_MAX_DEFAULT, until a
// different range is stored.

// Robot control for the ZSPR-01: joint naming, joint limits and joint targets, all in one
// task. The servo module moves and reads servos and owns calibration; this class decides
// where they should go.
//
// Positions in this class are CALIBRATED units: what Servo_Module::writePositionAt takes.
// The module adds the slot's calibration value to every position it writes, so a target
// sent through here is handed over as is: the module clamps it to the joint's limits.
//
// Joint targets: any task may call setJointTarget(); the robot task sends changed
// targets to the servos each period. Kinematics goes in Robot_Protocol::step(), which
// would turn a body-level goal into joint targets.
class Robot_Protocol : public Calibration_Interface
{
public:
    // True when begin() found that data in NVS and put it in the min / max arrays (at
    // least one usable entry). False means the default joint range is in use. Set once by
    // begin(); the boot screen reads them. (Calibration has its own flag,
    // calibration_loaded.)
    Master_Controller cInput;
    bool minimum_loaded = false;
    bool maximum_loaded = false;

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
    bool setJointTarget(uint8_t slot, int16_t pos, uint16_t speed = 0);

    // --- controller ------------------------------------------------------------
    // Any task or driver may write cInput (the generic master controller). Each robot task
    // period, mapController() turns it into one RobotCommand (the only place the layout is
    // decided), and controlTreads / controlArms / controlEars each act on their own part of it.
    // The mode (Start next, Select previous) decides what the sticks mean:
    //   Drive  left stick treads, right stick waist pivots
    //   Arms   left stick the left arm (up/down X, left/right rotate), right stick the right arm;
    //          L1 / R1 toggle the left / right arm out or in
    //   Ears   left stick up/down the left ear, right stick up/down the right ear
    // In every mode L2 / R2 drive the left / right tread forward (Y held: reverse), and they win
    // over the left stick in Drive mode. See mapController() in Robot_Protocol.cpp.
    enum class DriveMode : uint8_t
    {
        Drive,
        Arms,
        Ears,
    };
    static const char *driveModeName(DriveMode mode);
    DriveMode driveMode() const { return _driveMode; }
    void setDriveMode(DriveMode mode);

    // Extends (true) or retracts both arms, as the Arms app's button does. The controller's
    // L1 / R1 toggle each arm on its own, so this is what the arms are asked to do now.
    void setArmsExtend(bool on);
    bool armsExtended() const { return _cmd.armL.extend || _cmd.armR.extend; }

    // Back to the default pose, from the robot task on its next period: treads stopped, waist
    // level, arms retracted (rotate home, then in), ears centred, Drive mode. Safe from any task.
    void returnToDefault() { _homeRequested = true; }

    void controlTreads(void); // _cmd -> treads and waist pivot targets
    void controlArms(void);   // _cmd -> arm targets (extend / retract, X, rotation)
    void controlEars(void);   // _cmd -> ear targets

private:
    // What the robot is asked to do this period. Rates are -1000..1000 (full stick) and move a
    // target that then holds; treads are forward positive; pivots are an offset from mid.
    struct RobotCommand
    {
        int treadL = 0, treadR = 0;
        int pivotL = 0, pivotR = 0;
        struct ArmCmd
        {
            bool extend = false; // out (true) or in; toggled by the bumper
            int xRate = 0;
            int rotRate = 0;
        } armL, armR;
        int earL = 0, earR = 0;
    };
    RobotCommand _cmd;
    Master_Controller _prevIn = {}; // last period's input, for button presses
    volatile DriveMode _driveMode = DriveMode::Drive;
    float _earPos[2] = {SC_SERVO_MID_DEFAULT, SC_SERVO_MID_DEFAULT}; // left, right ear target
    bool _earInit[2] = {false, false};                                 // target taken from the servo yet
    void mapController();
    volatile bool _homeRequested = false;
    void applyDefaults();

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
        int dir;                      // rotation: +1 right arm, -1 left arm (mirrored joints)
        int extDir;                   // extension and shoulder: the side of mid the extension moves to when
                                      // extending (the shoulder goes the other way)
        bool extend = false;          // wanted
        bool extended = false;        // sent
        float zDeg = 0;               // rotation wanted, degrees
        float xNorm = 0;              // X wanted, 0..1000
        int xOff = 0, zOff = 0;       // wanted X (shoulder) and rotation, servo units
        int lastX = 0, lastZ = 0;     // last sent
        uint8_t phase = 0;            // retract: 0 rotate home, 1 wait for it, 2 pull in
        uint32_t phaseAt = 0;
    };
    Arm _armR{SLOT_AER, SLOT_ASR, SLOT_ARR, 1, -1};
    Arm _armL{SLOT_AEL, SLOT_ASL, SLOT_ARL, -1, 1};
    void stepArm(Arm &a);
};
