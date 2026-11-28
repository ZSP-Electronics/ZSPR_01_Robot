#include "Robot_Protocol.h"
#include "HAL_Robot_Module.h"
#include "NVS_Store.h"
#include "ZSPR_Trace.h"
#include <esp_task_wdt.h>
#include <string.h>

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

Robot_Protocol::Robot_Protocol(HAL_Robot_Module &robot) : _robot(robot)
{
    _mutex = xSemaphoreCreateMutex();
    for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
    {
        _pendMin[i] = SC_SERVO_MIN_DEFAULT;
        _pendMax[i] = SC_SERVO_MAX_DEFAULT;
    }
}

void Robot_Protocol::begin()
{
    if (_task)
        return;

    cInput.but_A = 0;
    cInput.but_B = 0;
    cInput.but_X = 0;
    cInput.but_Y = 0;
    cInput.dpad_up = 0;
    cInput.dpad_left = 0;
    cInput.dpad_right = 0;
    cInput.dpad_down = 0;
    cInput.start = 0;
    cInput.select = 0;
    cInput.but_L1 = 0;
    cInput.but_L2 = 0;
    cInput.but_L3 = 0;
    cInput.but_R1 = 0;
    cInput.but_R2 = 0;
    cInput.but_R3 = 0;
    cInput.joy_lx = 0;
    cInput.joy_ly = 0;
    cInput.joy_rx = 0;
    cInput.joy_ry = 0;
    cInput.speed = 0;

    // The servo module has found its servos (it loads the saved IDs itself); these replace the
    // default limits, direction and zero calibration with what was saved.
    if (_robot.servo)
    {
        minimum_loaded = _robot.servo->loadServoData(ServoSave::MINS);
        maximum_loaded = _robot.servo->loadServoData(ServoSave::MAXS);
        _robot.servo->loadServoData(ServoSave::INVERT);
        calibration_loaded = _robot.servo->loadServoData(ServoSave::CALS);
    }
    if (_robot.cli)
        _robot.cli->setCalibration(this); // the servo_cal_* commands work through us
    syncPending();
    xTaskCreatePinnedToCore(&Robot_Protocol::s_task, "robot", ROBOT_TASK_STACK_BYTES, this,
                            ROBOT_TASK_PRIORITY, &_task, ROBOT_TASK_CORE);
}

// The pending (edit) list starts from the limits Servo_Module holds.
void Robot_Protocol::syncPending()
{
    if (!_robot.servo)
        return;
    int16_t mins[SERVO_CAL_COUNT], maxs[SERVO_CAL_COUNT];
    for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
    {
        mins[i] = _robot.servo->limitMinAt(i + SERVO_FIRST_CONFIGURABLE_SLOT);
        maxs[i] = _robot.servo->limitMaxAt(i + SERVO_FIRST_CONFIGURABLE_SLOT);
    }
    xSemaphoreTake(_mutex, portMAX_DELAY);
    memcpy(_pendMin, mins, sizeof(_pendMin));
    memcpy(_pendMax, maxs, sizeof(_pendMax));
    xSemaphoreGive(_mutex);
}

// ---------------------------------------------------------------------------
// Table / state
// ---------------------------------------------------------------------------
bool Robot_Protocol::calibratable(uint8_t slot) const
{
    Servo_Module *servo = _robot.servo;
    if (!servo || !servo->enabled() || !servo->initialized())
        return false;
    if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || slot > MAX_SERVO_NUM)
        return false;
    return servo->calibratable(slot);
}

// Joint control is allowed when nothing else owns the servos.
bool Robot_Protocol::controlAllowed() const
{
    Servo_Module *servo = _robot.servo;
    return servo && servo->enabled() && servo->initialized() && _robot.mode() != ControlMode::Bottango && !_freeMove && !calibrationActive();
}

uint8_t Robot_Protocol::nextSlot(uint8_t from) const
{
    for (uint8_t s = from < SERVO_FIRST_CONFIGURABLE_SLOT ? SERVO_FIRST_CONFIGURABLE_SLOT : from; s <= MAX_SERVO_NUM; s++)
    {
        if (calibratable(s))
            return s;
    }
    return MAX_SERVO_NUM + 1; // past the last slot
}

int16_t Robot_Protocol::jointMin(uint8_t slot) const
{
    if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || slot > MAX_SERVO_NUM)
        return 0;
    return _robot.servo ? _robot.servo->limitMinAt(slot) : SC_SERVO_MIN_DEFAULT;
}

int16_t Robot_Protocol::jointMax(uint8_t slot) const
{
    if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || slot > MAX_SERVO_NUM)
        return 0;
    return _robot.servo ? _robot.servo->limitMaxAt(slot) : SC_SERVO_MAX_DEFAULT;
}

bool Robot_Protocol::setJointLimits(uint8_t slot, int16_t minPos, int16_t maxPos)
{
    if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || slot > MAX_SERVO_NUM)
        return false;
    if (minPos < SC_SERVO_MIN_DEFAULT || maxPos > SC_SERVO_MAX_DEFAULT || minPos >= maxPos)
        return false;
    Servo_Module *servo = _robot.servo;
    if (!servo)
        return false;
    // The module enforces its limits on every position write, whoever sends it (joint
    // targets, Bottango, CLI), and keeps them for the next boot.
    servo->setLimitsAt(slot, minPos, maxPos);
    if (servo->limitMinAt(slot) != minPos || servo->limitMaxAt(slot) != maxPos)
        return false; // the module did not take them
    syncPending();
    return servo->saveServoData(ServoSave::MINS) && servo->saveServoData(ServoSave::MAXS);
}

// ---------------------------------------------------------------------------
// Limit capture
// ---------------------------------------------------------------------------
bool Robot_Protocol::limitCaptureBegin()
{
    if (_freeMove)
        return true;
    Servo_Module *servo = _robot.servo;
    if (!servo || !servo->enabled() || !servo->initialized() || _robot.mode() == ControlMode::Bottango ||
        calibrationActive())
        return false;

    _freeMove = true; // first: the task stops sending targets
    syncPending();
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _dirty = 0;
    xSemaphoreGive(_mutex);

    for (uint8_t slot = SERVO_FIRST_CONFIGURABLE_SLOT; slot <= MAX_SERVO_NUM; slot++)
    {
        if (calibratable(slot))
            servo->torqueAt(slot, false);
    }
    return true;
}

bool Robot_Protocol::limitCapture(uint8_t slot, bool isMax, int16_t *captured)
{
    if (!_freeMove || !calibratable(slot))
        return false;
    const int calibrated = _robot.servo->readCalibratedPositionAt(slot); // direction and calibration taken off
    if (calibrated < 0)
        return false;
    const uint8_t i = slot - SERVO_FIRST_CONFIGURABLE_SLOT;
    const int16_t pos = (int16_t)clampi(calibrated, SC_SERVO_MIN_DEFAULT, SC_SERVO_MAX_DEFAULT);
    xSemaphoreTake(_mutex, portMAX_DELAY);
    (isMax ? _pendMax : _pendMin)[i] = pos;
    xSemaphoreGive(_mutex);
    if (captured)
        *captured = pos;
    return true;
}

int16_t Robot_Protocol::pendingMin(uint8_t slot) const
{
    if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || slot > MAX_SERVO_NUM)
        return 0;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    const int16_t v = _pendMin[slot - SERVO_FIRST_CONFIGURABLE_SLOT];
    xSemaphoreGive(_mutex);
    return v;
}

int16_t Robot_Protocol::pendingMax(uint8_t slot) const
{
    if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || slot > MAX_SERVO_NUM)
        return 0;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    const int16_t v = _pendMax[slot - SERVO_FIRST_CONFIGURABLE_SLOT];
    xSemaphoreGive(_mutex);
    return v;
}

bool Robot_Protocol::limitCaptureEnd(bool save)
{
    if (!_freeMove)
        return true;
    Servo_Module *servo = _robot.servo;

    // Torque back on, each joint holding where it was left.
    for (uint8_t slot = SERVO_FIRST_CONFIGURABLE_SLOT; slot <= MAX_SERVO_NUM; slot++)
    {
        if (!calibratable(slot))
            continue;
        const int pos = servo->readPositionAt(slot);
        if (pos >= 0)
            servo->writeRawPositionAt(slot, (int16_t)pos, ServoInitSpeed_SC, ServoInitACC_SC); // as read
        servo->torqueAt(slot, true);
        esp_task_wdt_reset();
    }

    bool ok = true;
    if (save)
    {
        int16_t pendMin[SERVO_CAL_COUNT], pendMax[SERVO_CAL_COUNT];
        xSemaphoreTake(_mutex, portMAX_DELAY);
        memcpy(pendMin, _pendMin, sizeof(pendMin));
        memcpy(pendMax, _pendMax, sizeof(pendMax));
        xSemaphoreGive(_mutex);
        for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
        {
            int16_t lo = pendMin[i], hi = pendMax[i];
            if (lo > hi)
            {
                const int16_t t = lo;
                lo = hi;
                hi = t;
            }
            if (lo < hi) // min == max keeps the old limits
                servo->setLimitsAt(i + SERVO_FIRST_CONFIGURABLE_SLOT, lo, hi);
        }
        ok = servo->saveServoData(ServoSave::MINS) && servo->saveServoData(ServoSave::MAXS);
    }
    // The pending list starts from the live limits again either way.
    syncPending();
    _freeMove = false;
    return ok;
}

// ---------------------------------------------------------------------------
// Joint control
// ---------------------------------------------------------------------------
bool Robot_Protocol::setJointTarget(uint8_t slot, int16_t pos, uint16_t speed)
{
    if (!controlAllowed() || !calibratable(slot))
        return false;
    const uint8_t i = slot - SERVO_FIRST_CONFIGURABLE_SLOT;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _target[i] = pos;
    _targetSpeed[i] = speed;
    _dirty |= (uint16_t)(1u << i);
    xSemaphoreGive(_mutex);
    return true;
}

void Robot_Protocol::sendTargets()
{
    if (!controlAllowed())
        return;

    uint16_t dirty;
    int16_t target[SERVO_CAL_COUNT];
    uint16_t speed[SERVO_CAL_COUNT];
    xSemaphoreTake(_mutex, portMAX_DELAY);
    dirty = _dirty;
    _dirty = 0;
    memcpy(target, _target, sizeof(target));
    memcpy(speed, _targetSpeed, sizeof(speed));
    xSemaphoreGive(_mutex);

    for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
    {
        if (!(dirty & (1u << i)))
            continue;
        // The servo module clamps to the slot's limits and adds its calibration value.
        _robot.servo->writePositionAt(i + SERVO_FIRST_CONFIGURABLE_SLOT, target[i], speed[i] ? speed[i] : ServoInitSpeed_SC, ServoInitACC_SC);
    }
}

// ---------------------------------------------------------------------------
// Robot Control Functions
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Controller mapping
// ---------------------------------------------------------------------------
// A stick value with the deadzone removed, rescaled to -1000..1000.
static int axis(int v)
{
    if (abs(v) <= DEADZONE)
        return 0;
    return constrain((v > 0 ? v - DEADZONE : v + DEADZONE) * 1000 / (1000 - DEADZONE), -1000, 1000);
}

// Stick value (+-1000, outside the deadzone) to a +-WAIST_PIVOT_RANGE offset.
static int pivotScaled(int v)
{
    return v > 0 ? map(v - DEADZONE, -1000, 1000, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE)
                 : map(v + DEADZONE, -1000, 1000, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE);
}

const char *Robot_Protocol::driveModeName(DriveMode mode)
{
    switch (mode)
    {
    case DriveMode::Drive:
        return "Drive";
    case DriveMode::Arms:
        return "Arms";
    case DriveMode::Ears:
        return "Ears";
    }
    return "?";
}

void Robot_Protocol::setDriveMode(DriveMode mode)
{
    if (mode == _driveMode)
        return;
    _driveMode = mode;
    ZTRACE(ztrace::ARM, "control mode: %s", driveModeName(mode));
}

// Everything back to rest. The arms retract through stepArm() (rotate home, wait, pull in); the
// treads and the waist follow _cmd, which is zero; the ears are sent to the middle.
void Robot_Protocol::applyDefaults()
{
    _cmd = RobotCommand();
    _prevIn = cInput; // a button still held isn't a new press
    setDriveMode(DriveMode::Drive);
    _earInit[0] = _earInit[1] = false;
    setJointTarget(SLOT_EAL, SC_SERVO_MID_DEFAULT, EAR_SPEED);
    setJointTarget(SLOT_EAR, SC_SERVO_MID_DEFAULT, EAR_SPEED);
    ZTRACE(ztrace::ARM, "returning to the default pose");
}

void Robot_Protocol::setArmsExtend(bool on)
{
    _cmd.armL.extend = on; // a plain bool: the robot task toggles it on a bumper press, this
    _cmd.armR.extend = on; // is the Arms app's button
}

// The one place the controller's layout is decided: cInput -> _cmd. Everything after this reads
// _cmd, never cInput, so an input can't mean two things.
//   Select / Start    previous / next mode (Drive, Arms, Ears)
//   L2 / R2, Y        tank drive in every mode: L2 the left tread, R2 the right, forward; Y held reverses
//   Drive mode        left stick drives the treads (when the triggers are idle), right stick tilts the waist
//   Arms mode         L1 / R1 toggle the left / right arm out or in; left stick = left arm
//                     (up/down X, left/right rotate), right stick = right arm
//   Ears mode         left stick up/down = left ear, right stick up/down = right ear
// The stick-driven joints take a rate (the target keeps moving while the stick is held and stays
// where it is when released); the waist takes a position (it springs back to level).
// Run from the robot task, when controlAllowed().
void Robot_Protocol::mapController()
{
    const Master_Controller in = cInput; // one consistent copy; other tasks write cInput
    const Master_Controller prev = _prevIn;
    _prevIn = in;
    const auto pressed = [](bool now, bool before)
    { return now && !before; };

    if (pressed(in.start, prev.start))
        setDriveMode((DriveMode)(((uint8_t)_driveMode + 1) % 3));
    if (pressed(in.select, prev.select))
        setDriveMode((DriveMode)(((uint8_t)_driveMode + 2) % 3));
    const DriveMode mode = _driveMode;

    RobotCommand &c = _cmd;
    c.treadL = c.treadR = c.pivotL = c.pivotR = 0;
    c.armL.xRate = c.armL.rotRate = c.armR.xRate = c.armR.rotRate = 0;
    c.earL = c.earR = 0;

    // --- treads: forward positive, -1000..1000 -----------------------------------
    if (in.but_L2 > DEADZONE || in.but_R2 > DEADZONE)
    {
        c.treadL = in.but_L2 > DEADZONE ? constrain(in.but_L2, 0, 1000) : 0;
        c.treadR = in.but_R2 > DEADZONE ? constrain(in.but_R2, 0, 1000) : 0;
        if (in.but_Y)
        {
            c.treadL = -c.treadL;
            c.treadR = -c.treadR;
        }
    }
    else if (mode == DriveMode::Drive && (abs(in.joy_lx) > DEADZONE || abs(in.joy_ly) > DEADZONE))
    {
        const int turn = abs(in.joy_lx) > DEADZONE ? in.joy_lx : 0; // turning right
        const int fwd = abs(in.joy_ly) > DEADZONE ? in.joy_ly : 0;  // forward
        c.treadL = constrain(fwd + turn, -1000, 1000);
        c.treadR = constrain(fwd - turn, -1000, 1000);
    }

    switch (mode)
    {
    case DriveMode::Drive:
        // Waist pivots: offset from mid, calibrated units. Outside Drive mode they stay 0, so
        // the waist returns to level.
        if (abs(in.joy_rx) > DEADZONE || abs(in.joy_ry) > DEADZONE)
        {
            int l1 = 0, r1 = 0, l2 = 0, r2 = 0;
            if (abs(in.joy_rx) > DEADZONE) // turning right
                l1 = r1 = pivotScaled(in.joy_rx);
            if (abs(in.joy_ry) > DEADZONE) // forward
            {
                l2 = -pivotScaled(in.joy_ry);
                r2 = pivotScaled(in.joy_ry);
            }
            c.pivotL = constrain(l1 + l2, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE);
            c.pivotR = constrain(r1 + r2, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE);
        }
        break;
    case DriveMode::Arms:
        if (pressed(in.but_L1, prev.but_L1))
            c.armL.extend = !c.armL.extend;
        if (pressed(in.but_R1, prev.but_R1))
            c.armR.extend = !c.armR.extend;
        c.armL.xRate = axis(in.joy_ly); // up = further out in X
        c.armL.rotRate = axis(in.joy_lx);
        c.armR.xRate = axis(in.joy_ry);
        c.armR.rotRate = axis(in.joy_rx);
        break;
    case DriveMode::Ears:
        c.earL = axis(in.joy_ly);
        c.earR = axis(in.joy_ry);
        break;
    }
}

// Treads and waist pivots from _cmd. Only values that changed are sent. Run from the robot
// task, when controlAllowed().
void Robot_Protocol::controlTreads(void)
{
    if (!_robot.servo)
        return;

    // The right tread is mounted mirrored: its servo turns the other way for forward.
    const int left = _cmd.treadL * TREAD_MAX_SPEED / 1000;
    const int right = -_cmd.treadR * TREAD_MAX_SPEED / 1000;
    if (left != _lastTreadL || right != _lastTreadR)
    {
        _robot.servo->writeWheelAt(SLOT_ST_LEFT, (int16_t)left);
        _robot.servo->writeWheelAt(SLOT_ST_RIGHT, (int16_t)right);
        _lastTreadL = left;
        _lastTreadR = right;
    }

    // Waist pivots, through setJointTarget() so limits and calibration apply and sendTargets()
    // does the bus write.
    const int posL = SC_SERVO_MID_DEFAULT + _cmd.pivotL;
    const int posR = SC_SERVO_MID_DEFAULT + _cmd.pivotR;
    // _last* only advances when the target was accepted, so a refused one is retried.
    if (posL != _lastPivotL && setJointTarget(SLOT_FL, (int16_t)posL, WAIST_PIVOT_SPEED))
        _lastPivotL = posL;
    if (posR != _lastPivotR && setJointTarget(SLOT_FR, (int16_t)posR, WAIST_PIVOT_SPEED))
        _lastPivotR = posR;
}

// Right arm joints move one way, left arm joints the other (dir): extension and rotation
// follow dir, the shoulder goes against the extension. X moves the shoulder.
void Robot_Protocol::stepArm(Arm &a)
{
    const int mid = SC_SERVO_MID_DEFAULT;
    const int travel = (int)lroundf(ARM_EXTEND_TRAVEL * RACK_DISTANCE_TO_DEG * SC_DEG_TO_SERVO);
    // _last* / phase only advance when the target was accepted, so a refused one is retried.
    auto go = [this](uint8_t slot, int pos)
    { return setJointTarget(slot, (int16_t)constrain(pos, (int)INT16_MIN, (int)INT16_MAX), ARM_SPEED); };

    const char *side = a.dir > 0 ? "RIGHT" : "LEFT";

    if (a.extend)
    {
        if (a.phase != 0)
            ZTRACE(ztrace::ARM, "%s arm: extend requested while retracting, retract abandoned", side);
        a.phase = 0; // extended again while retracting: start over
        if (!a.extended)
        {
            if (go(a.extendSlot, mid + a.extDir * travel) && go(a.shoulderSlot, mid - a.extDir * travel - a.xOff))
            {
                a.extended = true;
                a.lastX = a.xOff;
                ZTRACE(ztrace::ARM, "%s arm: EXTENDING (extension to %d, shoulder to %d)", side, mid + a.extDir * travel,
                       mid - a.extDir * travel - a.xOff);
            }
        }
        else
        {
            if (a.xOff != a.lastX && go(a.shoulderSlot, mid - a.extDir * travel - a.xOff))
                a.lastX = a.xOff;
            if (a.zOff != a.lastZ && go(a.rotateSlot, mid + a.dir * a.zOff))
                a.lastZ = a.zOff;
        }
    }
    else if (a.extended)
    {
        // Retraction: rotate home first, give it time, then pull the extension and shoulder in.
        switch (a.phase)
        {
        case 0:
            if (a.lastZ == 0)
            {
                ZTRACE(ztrace::ARM, "%s arm: RETRACTING (already rotated home, pulling in)", side);
                a.phase = 2;
            }
            else if (go(a.rotateSlot, mid))
            {
                ZTRACE(ztrace::ARM, "%s arm: RETRACTING, step 1 of 2: rotating home", side);
                a.lastZ = 0;
                a.zDeg = 0;
                a.phaseAt = millis() + ARM_RETRACT_ROTATE_MS;
                a.phase = 1;
            }
            break;
        case 1:
            if ((int32_t)(millis() - a.phaseAt) >= 0)
            {
                ZTRACE(ztrace::ARM, "%s arm: rotate home time elapsed, pulling in", side);
                a.phase = 2;
            }
            break;
        default:
            if (go(a.extendSlot, mid) && go(a.shoulderSlot, mid))
            {
                ZTRACE(ztrace::ARM, "%s arm: RETRACTED (extension and shoulder sent home)", side);
                a.extended = false;
                a.lastX = 0;
                a.phase = 0;
            }
            break;
        }
    }
}

// Arms from _cmd: each arm's extend / retract, and X (shoulder) and rotation moved by the stick
// rates, through setJointTarget(). Run from the robot task, when controlAllowed().
void Robot_Protocol::controlArms(void)
{
    if (!_robot.servo)
        return;

    // X: 0..1000 -> ARM_TRAVEL_X_MIN..MAX (rack distance units) -> servo units.
    const auto xUnits = [](float norm)
    {
        const float f = constrain(norm, 0.0f, 1000.0f) / 1000.0f;
        const float dist = ARM_TRAVEL_X_MIN + (ARM_TRAVEL_X_MAX - ARM_TRAVEL_X_MIN) * f;
        return (int)lroundf(dist * RACK_DISTANCE_TO_DEG * SC_DEG_TO_SERVO);
    };

    struct Side
    {
        Arm *arm;
        const RobotCommand::ArmCmd *cmd;
    };
    const Side sides[2] = {{&_armR, &_cmd.armR}, {&_armL, &_cmd.armL}};
    for (const Side &s : sides)
    {
        Arm &a = *s.arm;
        a.extend = s.cmd->extend;
        if (a.extend)
        {
            // Rates are -1000..1000 per full stick; positions hold when the stick is released.
            a.xNorm = constrain(a.xNorm + s.cmd->xRate * ARM_X_STEP / 1000.0f, 0.0f, 1000.0f);
            a.zDeg = constrain(a.zDeg + s.cmd->rotRate * ARM_ROTATE_STEP_DEG / 1000.0f, (float)ARM_ROTATE_Z_MIN, (float)ARM_ROTATE_Z_MAX);
        }
        else
        {
            a.xNorm = 0; // retracted: X starts from 0 when the arm comes out again
        }
        a.xOff = xUnits(a.xNorm);
        a.zOff = (int)lroundf(a.zDeg * SC_DEG_TO_SERVO);
        stepArm(a);
    }
}

// Ears from _cmd: one joint each. The stick rate moves the ear's target; the first time an ear
// is moved its target starts from where it is, so it doesn't jump.
void Robot_Protocol::controlEars(void)
{
    if (!_robot.servo)
        return;
    const uint8_t slots[2] = {SLOT_EAL, SLOT_EAR};
    const int rates[2] = {_cmd.earL, _cmd.earR};
    for (uint8_t i = 0; i < 2; i++)
    {
        if (rates[i] == 0)
            continue;
        if (!_earInit[i])
        {
            const int now = _robot.servo->readCalibratedPositionAt(slots[i]);
            if (now < 0)
                continue; // the servo didn't answer; try again next period
            _earPos[i] = now;
            _earInit[i] = true;
        }
        _earPos[i] = constrain(_earPos[i] + rates[i] * EAR_STEP / 1000.0f, (float)jointMin(slots[i]), (float)jointMax(slots[i]));
        setJointTarget(slots[i], (int16_t)lroundf(_earPos[i]), EAR_SPEED);
    }
}

// ---------------------------------------------------------------------------
// Task
// ---------------------------------------------------------------------------
void Robot_Protocol::step()
{
    stepCalibration(); // first: a run in progress takes the servos (controlAllowed() is false)

    // Kinematics goes here: turn a body-level goal into joint targets with
    // setJointTarget() before they are sent.

    if (controlAllowed())
    {
        if (_homeRequested)
        {
            _homeRequested = false;
            applyDefaults();
        }
        mapController(); // cInput -> _cmd
        controlTreads(); // _cmd -> treads and waist pivot targets
        controlArms();   // _cmd -> arm targets
        controlEars();   // _cmd -> ear targets
    }
    else
    {
        _earInit[0] = _earInit[1] = false; // the ears may have moved; start from where they are
    }

    sendTargets();
}

void Robot_Protocol::s_task(void *arg)
{
    static_cast<Robot_Protocol *>(arg)->run();
}

void Robot_Protocol::run()
{
    esp_task_wdt_add(nullptr);

    TickType_t lastWake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(ROBOT_TASK_PERIOD_MS);

    while (1)
    {
        step();
        esp_task_wdt_reset();

        if (xTaskDelayUntil(&lastWake, period) == pdFALSE)
        {
            vTaskDelay(1);
            lastWake = xTaskGetTickCount();
        }
    }
}

// ---------------------------------------------------------------------------
// Servo calibration
// ---------------------------------------------------------------------------
static const char *calName(Robot_Protocol::CalState c)
{
    switch (c)
    {
    case Robot_Protocol::CalState::Idle:
        return "idle";
    case Robot_Protocol::CalState::Warning:
        return "warning shown, waiting for Continue";
    case Robot_Protocol::CalState::Countdown:
        return "countdown to first movement";
    case Robot_Protocol::CalState::Moving:
        return "moving servos to the reference pose";
    case Robot_Protocol::CalState::Settling:
        return "waiting for servos to arrive";
    case Robot_Protocol::CalState::Releasing:
        return "releasing torque (set the horns by hand)";
    case Robot_Protocol::CalState::Released:
        return "released, waiting for Confirm";
    case Robot_Protocol::CalState::Finishing:
        return "reading positions and saving";
    case Robot_Protocol::CalState::Done:
        return "DONE, values stored";
    case Robot_Protocol::CalState::Failed:
        return "FAILED";
    }
    return "?";
}

const char *Robot_Protocol::calibrationGroupName(CalGroup group)
{
    switch (group)
    {
    case CalGroup::All:
        return "all servos";
    case CalGroup::Ears:
        return "ears";
    case CalGroup::LeftArm:
        return "left arm";
    case CalGroup::RightArm:
        return "right arm";
    }
    return "?";
}

bool Robot_Protocol::groupHas(CalGroup group, uint8_t slot)
{
    switch (group)
    {
    case CalGroup::All:
        return true;
    case CalGroup::Ears:
        return slot == SLOT_EAR || slot == SLOT_EAL;
    case CalGroup::LeftArm:
        return slot == SLOT_AEL || slot == SLOT_ASL || slot == SLOT_ARL;
    case CalGroup::RightArm:
        return slot == SLOT_AER || slot == SLOT_ASR || slot == SLOT_ARR;
    }
    return false;
}

bool Robot_Protocol::calibrationAvailable(CalGroup group) const
{
    Servo_Module *servo = _robot.servo;
    if (!(servo && servo->enabled() && servo->initialized() && !servo->pollingPaused()))
        return false;
    for (uint8_t slot = 1; slot <= servo->numberOfServos(); slot++)
    {
        if (groupHas(group, slot) && servo->calibratable(slot))
            return true;
    }
    return false;
}

bool Robot_Protocol::calibrationStart(CalGroup group)
{
    if (!calibrationAvailable(group) || calibrationActive())
        return false;
    _abortRequested = false;
    _calGroup = group;
    ZTRACE(ztrace::SERVO, "calibration requested for %s", calibrationGroupName(group));
    _cal = CalState::Warning; // last: stepCalibration() acts on this
    return true;
}

void Robot_Protocol::calibrationContinue()
{
    if (_cal != CalState::Warning)
        return;
    _calT0 = millis();
    _cal = CalState::Countdown;
}

void Robot_Protocol::calibrationConfirm()
{
    if (_cal == CalState::Released)
        _cal = CalState::Finishing;
}

void Robot_Protocol::calibrationAbort()
{
    if (calibrationActive())
        _abortRequested = true;
}

void Robot_Protocol::calibrationReset()
{
    if (_cal == CalState::Done || _cal == CalState::Failed)
        _cal = CalState::Idle;
}

uint32_t Robot_Protocol::calibrationCountdownMs() const
{
    if (_cal != CalState::Countdown)
        return 0;
    const uint32_t el = millis() - _calT0;
    return el >= SERVO_CAL_COUNTDOWN_MS ? 0 : SERVO_CAL_COUNTDOWN_MS - el;
}

int16_t Robot_Protocol::calibrationValue(uint8_t slot) const
{
    return _robot.servo ? _robot.servo->calibrationAt(slot) : 0;
}

bool Robot_Protocol::setCalibration(uint8_t slot)
{
    if (!_robot.servo)
        return false;
    _robot.servo->setCalibrationAt(slot);
    if (!saveCalibration())
        return false;
    calibration_loaded = true;
    return true;
}

bool Robot_Protocol::saveCalibration()
{
    Servo_Module *servo = _robot.servo;
    if (!servo)
        return false;
    return servo->saveServoData(ServoSave::CALS);
}

bool Robot_Protocol::loadCalibration()
{
    Servo_Module *servo = _robot.servo;
    if (!servo || !servo->loadServoData(ServoSave::CALS))
        return false;
    calibration_loaded = true;
    return true;
}

bool Robot_Protocol::clearCalibration()
{
    Servo_Module *servo = _robot.servo;
    calibration_loaded = false;
    return servo && servo->clearServoData(ServoSave::CALS);
}

uint8_t Robot_Protocol::nextCalSlot(uint8_t from) const
{
    Servo_Module *servo = _robot.servo;
    const uint8_t n = servo ? servo->numberOfServos() : 0;
    for (uint8_t s = from < 1 ? 1 : from; s <= n; s++)
    {
        if (groupHas(_calGroup, s) && servo->calibratable(s))
            return s;
    }
    return n + 1;
}

// Torque back on for every calibratable servo, each told to hold where it is first so it doesn't
// jump back to the reference goal. With `store`, calibration = position read - reference, saved
// to NVS. False if a servo didn't answer (its value is left as it was) or the save failed.
bool Robot_Protocol::finishCalibration(bool store)
{
    Servo_Module *servo = _robot.servo;
    const uint8_t n = servo->numberOfServos();
    bool ok = true;
    for (uint8_t slot = nextCalSlot(1); slot <= n; slot = nextCalSlot(slot + 1))
    {
        if (!servo->holdPositionAt(slot, store))
            ok = false;
        servo->torqueAt(slot, true);
        esp_task_wdt_reset(); // a silent servo costs its bus timeout
    }
    if (!store)
        return ok;
    const bool saved = saveCalibration();
    if (saved)
        calibration_loaded = true;
    return saved && ok;
}

void Robot_Protocol::traceCalState()
{
    const CalState c = _cal;
    if (c == _calTraced)
        return;
    ZTRACE(ztrace::SERVO, "calibration: %s -> %s", calName(_calTraced), calName(c));
    _calTraced = c;
}

// One step per robot task period, so other tasks' bus traffic interleaves.
void Robot_Protocol::stepCalibration()
{
    traceCalState();
    Servo_Module *servo = _robot.servo;
    if (!servo || !calibrationActive())
        return;
    if (_abortRequested || servo->pollingPaused())
    {
        _abortRequested = false;
        finishCalibration(false); // torque back on, store nothing
        _cal = CalState::Idle;
        traceCalState();
        return;
    }

    const uint8_t n = servo->numberOfServos();
    switch (_cal)
    {
    case CalState::Countdown:
        if (millis() - _calT0 >= SERVO_CAL_COUNTDOWN_MS)
        {
            _calSlot = nextCalSlot(1);
            _cal = CalState::Moving;
        }
        break;
    case CalState::Moving:
        if (_calSlot > n)
        {
            _calT0 = millis();
            _calPoll = 0;
            _cal = CalState::Settling;
        }
        else
        {
            // Slow, so a finger or loose part has time to be noticed. Raw: the reference pose
            // is where the horns are meant to be, whatever the old value.
            servo->writeRawPositionAt(_calSlot, SC_SERVO_MID_DEFAULT, SERVO_CAL_SPEED, SERVO_CAL_ACC);
            _calSlot = nextCalSlot(_calSlot + 1);
        }
        break;
    case CalState::Settling:
    {
        const uint32_t now = millis();
        if (now - _calT0 >= SERVO_CAL_SETTLE_MS)
        {
            _calSlot = nextCalSlot(1);
            _cal = CalState::Releasing;
        }
        else if (now - _calPoll >= SERVO_CAL_POLL_MS)
        {
            _calPoll = now;
            // Arrived when every servo reads within tolerance. One that does not answer is not
            // waited for; finishing reports it.
            bool arrived = true;
            for (uint8_t slot = nextCalSlot(1); slot <= n; slot = nextCalSlot(slot + 1))
            {
                const int pos = servo->readPositionAt(slot);
                if (pos >= 0 && abs(pos - SC_SERVO_MID_DEFAULT) > SERVO_CAL_TOLERANCE)
                    arrived = false;
                esp_task_wdt_reset();
            }
            if (arrived)
            {
                _calSlot = nextCalSlot(1);
                _cal = CalState::Releasing;
            }
        }
        break;
    }
    case CalState::Releasing:
        if (_calSlot > n)
        {
            _cal = CalState::Released;
        }
        else
        {
            servo->torqueAt(_calSlot, false);
            _calSlot = nextCalSlot(_calSlot + 1);
        }
        break;
    case CalState::Finishing:
        _cal = finishCalibration(true) ? CalState::Done : CalState::Failed;
        break;
    default: // Warning, Released: waiting on the caller
        break;
    }
    traceCalState();
}
