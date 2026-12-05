#include "Manual_Operation.h"
#include "ZSPR_Trace.h"
#include <string.h>

Manual_Operation::Manual_Operation(HAL_Robot_Module &robot, Joint_Interface &joints) : _robot(robot), _joints(joints)
{
    _mutex = xSemaphoreCreateMutex();
}

// ---------------------------------------------------------------------------
// Controller state
// ---------------------------------------------------------------------------
void Manual_Operation::setInput(const Master_Controller &in)
{
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _in = in;
    xSemaphoreGive(_mutex);
}

Master_Controller Manual_Operation::input() const
{
    xSemaphoreTake(_mutex, portMAX_DELAY);
    const Master_Controller in = _in;
    xSemaphoreGive(_mutex);
    return in;
}

void Manual_Operation::releaseAll()
{
    setInput(Master_Controller{});
}

void Manual_Operation::setArmsExtend(bool on)
{
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _in.but_R1 = on;
    _in.but_L1 = on;
    xSemaphoreGive(_mutex);
}

// ---------------------------------------------------------------------------
// Robot Control Functions
// ---------------------------------------------------------------------------
void Manual_Operation::step()
{
    if (!_robot.servo)
        return;
    const Master_Controller in = input(); // one consistent copy; other tasks write the state
    controlTreads(in);
    controlArms(in);
}

void Manual_Operation::stopTreads()
{
    if (!_robot.servo || (_lastTreadL == 0 && _lastTreadR == 0))
        return;
    _robot.servo->writeWheelAt(SLOT_ST_LEFT, 0);
    _robot.servo->writeWheelAt(SLOT_ST_RIGHT, 0);
    _lastTreadL = _lastTreadR = 0;
}

// Stick value (+-1000, outside the deadzone) to a +-WAIST_PIVOT_RANGE offset.
static int pivotScaled(int v)
{
    return v > 0 ? map(v - DEADZONE, -1000, 1000, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE)
                 : map(v + DEADZONE, -1000, 1000, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE);
}

// Drives from the controller state.
//   Left stick:  treads (ST wheel servos), x turns, y drives.
//   Right stick: waist pivots (SC servos), through setJointTarget() so limits and
//                calibration apply and Robot_Protocol::sendTargets() does the bus write.
// Only values that changed are sent.
void Manual_Operation::controlTreads(const Master_Controller &in)
{
    // --- treads -----------------------------------------------------------------
    int left = 0, right = 0;
    if (abs(in.joy_lx) > DEADZONE || abs(in.joy_ly) > DEADZONE)
    {
        const int turn = abs(in.joy_lx) > DEADZONE ? in.joy_lx : 0; // turning right
        const int fwd = abs(in.joy_ly) > DEADZONE ? in.joy_ly : 0;  // forward
        left = constrain(turn + fwd, -1000, 1000);
        right = constrain(turn - fwd, -1000, 1000);
    }
    left = left * TREAD_MAX_SPEED / 1000;
    right = right * TREAD_MAX_SPEED / 1000;
    if (left != _lastTreadL || right != _lastTreadR)
    {
        _robot.servo->writeWheelAt(SLOT_ST_LEFT, (int16_t)left);
        _robot.servo->writeWheelAt(SLOT_ST_RIGHT, (int16_t)right);
        _lastTreadL = left;
        _lastTreadR = right;
    }

    // --- waist pivots -----------------------------------------------------------
    int pivotL = 0, pivotR = 0; // offset from mid, calibrated units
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
        pivotL = constrain(l1 + l2, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE);
        pivotR = constrain(r1 + r2, -WAIST_PIVOT_RANGE, WAIST_PIVOT_RANGE);
    }
    const int posL = SC_SERVO_MID_DEFAULT + pivotL;
    const int posR = SC_SERVO_MID_DEFAULT + pivotR;
    // _last* only advances when the target was accepted, so a refused one is retried.
    if (posL != _lastPivotL && _joints.setJointTarget(SLOT_FL, (int16_t)posL, WAIST_PIVOT_SPEED))
        _lastPivotL = posL;
    if (posR != _lastPivotR && _joints.setJointTarget(SLOT_FR, (int16_t)posR, WAIST_PIVOT_SPEED))
        _lastPivotR = posR;
}

// Right arm joints move one way, left arm joints the other (dir): extension and rotation
// follow dir, the shoulder goes against the extension. X moves the shoulder.
void Manual_Operation::stepArm(Arm &a)
{
    const int mid = SC_SERVO_MID_DEFAULT;
    const int travel = (int)lroundf(ARM_EXTEND_TRAVEL * RACK_DISTANCE_TO_DEG * SC_DEG_TO_SERVO);
    // _last* / phase only advance when the target was accepted, so a refused one is retried.
    auto go = [this](uint8_t slot, int pos)
    { return _joints.setJointTarget(slot, (int16_t)constrain(pos, (int)INT16_MIN, (int)INT16_MAX), ARM_SPEED); };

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

// Arms from the controller state (see the header for the mapping), through setJointTarget().
void Manual_Operation::controlArms(const Master_Controller &in)
{
    _armR.extend = in.but_R1;
    _armL.extend = in.but_L1;

    // X: trigger 0..1000 -> ARM_TRAVEL_X_MIN..MAX (rack distance units) -> servo units.
    const auto xUnits = [](int trigger)
    {
        const float f = constrain(trigger, 0, 1000) / 1000.0f;
        const float dist = ARM_TRAVEL_X_MIN + (ARM_TRAVEL_X_MAX - ARM_TRAVEL_X_MIN) * f;
        return (int)lroundf(dist * RACK_DISTANCE_TO_DEG * SC_DEG_TO_SERVO);
    };
    _armR.xOff = xUnits(in.but_R2);
    _armL.xOff = xUnits(in.but_L2);

    // Rotation: d-pad nudges while the arm is extended.
    const int dz = (in.dpad_right ? 1 : 0) - (in.dpad_left ? 1 : 0);
    for (Arm *arm : {&_armR, &_armL})
    {
        if (arm->extend && dz != 0)
            arm->zDeg = constrain(arm->zDeg + dz * ARM_ROTATE_STEP_DEG, (int)ARM_ROTATE_Z_MIN, (int)ARM_ROTATE_Z_MAX);
        arm->zOff = (int)lroundf(arm->zDeg * SC_DEG_TO_SERVO);
    }

    stepArm(_armR);
    stepArm(_armL);
}
