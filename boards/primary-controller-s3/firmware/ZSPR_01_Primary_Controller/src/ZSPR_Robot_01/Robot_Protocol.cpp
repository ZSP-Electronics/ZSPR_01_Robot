#include "Robot_Protocol.h"
#include "HAL_Robot_Module.h"
#include "NVS_Store.h"
#include "ZSPR_Trace.h"
#include "animations/AnimationCommands_animations.h" // Animation animations[], NUM_ANIMATIONS (this file only: the data is static)
#include <esp_task_wdt.h>
#include <string.h>

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

Robot_Protocol::Robot_Protocol(HAL_Robot_Module &robot) : manual(robot, *this), _robot(robot)
{
    for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
        _animLast[i] = -1;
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
// Animations
// ---------------------------------------------------------------------------
// One curve row (see AnimationCommands_animations.h) is a cubic Bezier over its duration:
// start point (0, startMove), control points (startTanX, startMove + startTanY) and
// (duration + endTanX, endMove + endTanY), end point (duration, endMove). Time is the
// curve's x axis, so x(u) is inverted for u and the movement is y(u).
#define ANIM_MOVE_MAX 8192.0f // Bottango movement range, 0..ANIM_MOVE_MAX
// Each period the curve is evaluated ANIM_LOOKAHEAD_MS ahead and the servo is told to be there
// in exactly that time, so it travels the curve as straight segments of the animation's own
// timing. Two robot periods: the next write lands before the servo arrives, so it never stops
// between segments.
#define ANIM_LOOKAHEAD_MS (2 * ROBOT_TASK_PERIOD_MS)

static float animCurveValue(const int32_t *row, float t)
{
    const float dur = (float)row[CMD_DURATION_MS];
    const float endMove = (float)row[CMD_END_MOVE];
    if (dur <= 0.0f || t >= dur)
        return endMove;
    if (t <= 0.0f)
        return (float)row[CMD_START_MOVE];

    const float x1 = constrain((float)row[CMD_START_TAN_X], 0.0f, dur);
    const float x2 = constrain(dur + (float)row[CMD_END_TAN_X], 0.0f, dur);
    const float y0 = (float)row[CMD_START_MOVE];
    const float y1 = y0 + (float)row[CMD_START_TAN_Y];
    const float y2 = endMove + (float)row[CMD_END_TAN_Y];

    // x(u) rises with u for control points inside 0..dur: bisect.
    float lo = 0.0f, hi = 1.0f, u = 0.5f;
    for (int i = 0; i < 16; i++)
    {
        u = 0.5f * (lo + hi);
        const float v = 1.0f - u;
        const float x = 3.0f * v * v * u * x1 + 3.0f * v * u * u * x2 + u * u * u * dur;
        if (x < t)
            lo = u;
        else
            hi = u;
    }
    const float v = 1.0f - u;
    const float y = v * v * v * y0 + 3.0f * v * v * u * y1 + 3.0f * v * u * u * y2 + u * u * u * endMove;
    return constrain(y, 0.0f, ANIM_MOVE_MAX);
}

// Servo slot of a Bottango motor identifier (the servo's default bus ID), 0 if none.
static uint8_t animSlotOfMotor(int32_t id)
{
    for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
        if (SERVO_SLOT_ID[i] == id)
            return i + 1;
    return 0;
}

static uint32_t animLength(const Animation &a, bool loop)
{
    uint32_t len = 0;
    for (uint16_t i = 0; i < a.numCommands; i++)
        len = max(len, (uint32_t)(a.commands[i][CMD_START_MS] + a.commands[i][CMD_DURATION_MS]));
    if (loop)
        for (uint16_t i = 0; i < a.numLoops; i++)
            len = max(len, (uint32_t)(a.loops[i][CMD_START_MS] + a.loops[i][CMD_DURATION_MS]));
    return len;
}

uint8_t Robot_Protocol::animationCount() const { return (uint8_t)NUM_ANIMATIONS; }

const char *Robot_Protocol::animationName(uint8_t index) const
{
    return index < NUM_ANIMATIONS ? animations[index].name : "";
}

uint32_t Robot_Protocol::animationDurationMs(uint8_t index, bool loop) const
{
    return index < NUM_ANIMATIONS ? animLength(animations[index], loop) : 0;
}

bool Robot_Protocol::animationPlay(uint8_t index, bool loop)
{
    if (index >= NUM_ANIMATIONS || !controlAllowed())
        return false;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _animReq = index;
    _animReqLoop = loop;
    _animStopReq = false;
    xSemaphoreGive(_mutex);
    return true;
}

void Robot_Protocol::animationStop()
{
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _animReq = -1;
    _animStopReq = true;
    xSemaphoreGive(_mutex);
}

void Robot_Protocol::endAnimation()
{
    if (_animCur >= 0)
        ZTRACE(ztrace::SERVO, "animation '%s' ended", animations[_animCur].name);
    _animCur = -1;
    _animProgress = 0;
}

// Robot task. Takes a start / stop request, then drives the running animation's joints: per
// motor, the curve with the latest start at or before the look-ahead time (a finished curve
// holds its end movement; a motor with no curve started yet is left alone). The target is the
// curve's value ANIM_LOOKAHEAD_MS ahead of now, written with a move time equal to the time
// left until then (an SC servo's WritePos "Time" field, which Servo_Module calls speed), so
// the servo's speed follows the curve. Written only when the target changes.
void Robot_Protocol::stepAnimation()
{
    int req;
    bool loop, stop;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    req = _animReq;
    loop = _animReqLoop;
    stop = _animStopReq;
    _animReq = -1;
    _animStopReq = false;
    xSemaphoreGive(_mutex);

    if (stop)
        endAnimation();
    if (req >= 0 && controlAllowed())
    {
        manual.stopTreads();
        for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
            _animLast[i] = -1;
        _animLoop = loop;
        _animLen = animLength(animations[req], loop);
        _animT0 = millis();
        _animCur = req;
        ZTRACE(ztrace::SERVO, "animation '%s' started%s", animations[req].name, loop ? " (loop)" : "");
    }
    if (_animCur < 0)
        return;
    if (!controlAllowed()) // Bottango, calibration or limit capture took the servos
    {
        endAnimation();
        return;
    }

    const Animation &an = animations[_animCur];
    uint32_t t = millis() - _animT0;
    bool last = false;
    if (t >= _animLen)
    {
        if (_animLoop && _animLen > 0)
        {
            _animT0 += _animLen * (t / _animLen); // next pass; keeps the phase if a period ran long
            t = millis() - _animT0;
        }
        else
        {
            t = _animLen;
            last = true; // write the final pose, then stop
        }
    }

    // Time the servos should reach their targets at, and the move time to get there.
    const uint32_t tn = min(t + (uint32_t)ANIM_LOOKAHEAD_MS, _animLen);
    const uint16_t moveMs = (uint16_t)(tn - t);

    const int32_t *best[SERVO_CAL_COUNT] = {};
    int32_t bestStart[SERVO_CAL_COUNT];
    auto consider = [&](const int32_t(*rows)[ANIM_CMD_COLS], uint16_t n)
    {
        for (uint16_t r = 0; r < n; r++)
        {
            const uint8_t slot = animSlotOfMotor(rows[r][CMD_ID]);
            if (slot < SERVO_FIRST_CONFIGURABLE_SLOT || rows[r][CMD_START_MS] > (int32_t)tn)
                continue;
            const uint8_t i = slot - SERVO_FIRST_CONFIGURABLE_SLOT;
            if (!best[i] || rows[r][CMD_START_MS] >= bestStart[i])
            {
                best[i] = rows[r];
                bestStart[i] = rows[r][CMD_START_MS];
            }
        }
    };
    consider(an.commands, an.numCommands);
    if (_animLoop)
        consider(an.loops, an.numLoops);

    for (uint8_t i = 0; i < SERVO_CAL_COUNT; i++)
    {
        if (!best[i])
            continue;
        const uint8_t slot = i + SERVO_FIRST_CONFIGURABLE_SLOT;
        const float y = animCurveValue(best[i], (float)((int32_t)tn - bestStart[i]));
        const int16_t pos = (int16_t)lroundf(y * (float)SC_SERVO_MAX_DEFAULT / ANIM_MOVE_MAX);
        if (pos == _animLast[i] || !calibratable(slot))
            continue;
        // Move time = moveMs (the module's "speed" argument is the SC Time field), no speed
        // limit. The module clamps to the joint's limits and adds its calibration value. The
        // first write of a motor also covers the distance from wherever it was at the start.
        _robot.servo->writePositionAt(slot, pos, moveMs, 0);
        _animLast[i] = pos;
    }

    _animProgress = _animLen ? (uint16_t)(1000UL * t / _animLen) : 0;
    if (last)
        endAnimation();
}

// ---------------------------------------------------------------------------
// Task
// ---------------------------------------------------------------------------
void Robot_Protocol::step()
{
    stepCalibration(); // first: a run in progress takes the servos (controlAllowed() is false)

    stepAnimation(); // requests, then the running animation's targets

    // Kinematics goes here: turn a body-level goal into joint targets with
    // setJointTarget() before they are sent.

    // An animation owns the joints while it plays; otherwise the controller does.
    if (_animCur < 0 && controlAllowed())
        manual.step(); // controller state -> treads, waist pivot and arm targets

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
