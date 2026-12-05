#pragma once

#include <Arduino.h>
#include "Universal_Module.h"
#include <esp_task_wdt.h>
#include <SCServo.h>
#include "hardware_config.h"
// #include "board_io.h"
#include "NVS_Store.h"
#include "ZSPR_Trace.h"
#include "robot_defines.h" // MAX_SERVO_NUM, SERVO_SLOT_ID, SERVO_SLOT_NAME

#define SCSERVOTYPE 5
#define STSERVOTYPE 9
#define SERVO_MAX_ID 253

#define ServoInitACC_SC 0
#define ServoMaxSpeed_SC 1500
#define MaxSpeed_X_SC 1500
#define ServoInitSpeed_SC 800

#define SC_SERVO_MIN_DEFAULT 0
#define SC_SERVO_MID_DEFAULT 511
#define SC_SERVO_MAX_DEFAULT 1023

#define ST_SERVO_MIN_DEFAULT 0
#define ST_SERVO_MID_DEFAULT 2047
#define ST_SERVO_MAX_DEFAULT 4095

#define ServoInitACC_ST 100
#define ServoMaxSpeed_ST 4000
#define MaxSpeed_X_ST 4000
#define ServoInitSpeed_ST 2000

// Running a calibration (moving the servos to the reference pose, reading the offsets, storing
// them) is Robot_Protocol's job. This module holds each slot's calibration value and applies it.

struct servo_data
{
    int servoID;
    int ServoType;
    int16_t loadRead;
    int16_t speedRead;
    byte voltageRead;
    int16_t currentRead;
    int16_t posRead;
    int16_t modeRead = 0;
    int16_t temperRead;
    bool Torque_List;
    int16_t calibration = 0; // raw units added to every position written (SC servos); 0 = uncalibrated
    bool invertDir = false;  // True if the servo's direction is inverted
    int16_t minLimit = SC_SERVO_MIN_DEFAULT;
    int16_t maxLimit = SC_SERVO_MAX_DEFAULT;
    bool failure;
};

enum class ServoCmd : uint8_t
{
    Stop,      // release and re-enable torque
    SetMiddle, // ST servos: store current position as middle
    SetId,     // in: new bus ID (UINT)
};

// What saveServoData / loadServoData / clearServoData work on. IDS is also the servo order
// (the ID in each slot).
enum class ServoSave : uint8_t
{
    IDS,
    MINS,
    MAXS,
    INVERT,
    CALS,
};

class Servo_Module : public Universal_Module
{
public:
    SCSCL sc;
    SMS_STS st;

    Servo_Module(bool enable, const int16_t numberOfServos = -1) : Universal_Module(enable)
    {
        // One slot per joint (MAX_SERVO_NUM); a smaller count tracks fewer of them.
        _numberOfServos = (numberOfServos < 0 || numberOfServos > MAX_SERVO_NUM) ? MAX_SERVO_NUM : numberOfServos;
        _slotNames = SERVO_SLOT_NAME;
    }

    return_codes_t setup() override
    {
        if (_enabled)
        {
            Serial1.begin(1000000, SERIAL_8N1, BOARD_MOTOR_RX, BOARD_MOTOR_TX);
            sc.pSerial = &Serial1;
            st.pSerial = &Serial1;

            // Every slot starts empty, with its default bus ID; refreshServoList() swaps in the
            // saved IDs and finds out what answers.
            for (int i = 0; i < MAX_SERVO_NUM; i++)
            {
                servoData[i] = servo_data();
                servoData[i].Torque_List = true;
                servoData[i].ServoType = -1;
                servoData[i].failure = 1;
            }
            applyDefaultIds();

            uint32_t start_time = millis();
            while (!Serial1)
            {

                if (millis() - start_time > 1000)
                    return ERROR;
            }

            if (!refreshServoList())
            {
                _initialized = false;
                return ITEM_NOT_FOUND;
            }
        }
        return SUCCESS;
    }

    return_codes_t update() override
    {
        if (_enabled)
        {
            if (!_initialized)
                return ERROR;

            traceFlush();

            if (_pollPaused)
                return SUCCESS;

            for (int i = 0; i < _numberOfServos; i++)
            {
                if (servoData[i].ServoType == -1 || servoData[i].failure)
                    continue; // nothing answered in this slot
                getServoFeedBack(servoData[i].servoID);
                // A silent servo costs the library's IOTimeOut per read, so a
                // pass over many dead servos can outlast the task watchdog.
                // No-op if the calling task isn't subscribed.
                esp_task_wdt_reset();
            }
        }

        return SUCCESS;
    }

    // Lets the Bottango driver own the bus while it animates: feedback polling
    // stops (every poll would queue ahead of an animation write on the bus
    // lock), and writes stop waiting for the servos' replies (a missing servo
    // would otherwise cost IOTimeOut per write and stall the animation).
    // Both are lock-free / bus-lock-only so they are safe to call from any task
    // while the servo task is mid-pass.
    void pausePolling(bool pause) { _pollPaused = pause; }

    void setAckWait(bool wait)
    {
        BusLock bus(Bus::Servo); // Level is only read inside bus transactions
        sc.Level = wait ? 1 : 0;
        st.Level = wait ? 1 : 0;
    }

    void setSlotNames(const char *const *names)
    {
        _slotNames = names;
    }

    void setNumOfServos(int16_t numberOfServos)
    {
        _numberOfServos = numberOfServos < 0 ? 0 : (numberOfServos > MAX_SERVO_NUM ? MAX_SERVO_NUM : numberOfServos);
    }

    /*******************/
    /* SERVO FUNCTIONS */
    /*******************/
    // Each slot's default bus ID (SERVO_SLOT_ID).
    void applyDefaultIds()
    {
        DataLock lock(*this);
        for (int i = 0; i < MAX_SERVO_NUM; i++)
            servoData[i].servoID = SERVO_SLOT_ID[i];
    }

    // Finds what is on the bus: pings the ID each slot holds, the saved ones if there are any,
    // otherwise (or if none of those answer) the defaults. A servo whose ID is in no slot is
    // not tracked; the Servo ID app gives a servo an ID and the Servo Config app a slot.
    // False if nothing answered.
    bool refreshServoList()
    {
        if (!loadServoData(ServoSave::IDS))
            rescanSlots();
        if (foundCount() == 0)
        {
            applyDefaultIds();
            rescanSlots();
        }
        if (foundCount() == 0)
            return false;
        _initialized = true;
        return true;
    }

    int foundCount() const
    {
        DataLock lock(*this);
        int found = 0;
        for (int i = 0; i < _numberOfServos; i++)
        {
            if (servoData[i].ServoType != -1)
                found++;
        }
        return found;
    }

    void getServoFeedBack(byte servoID)
    {
        DataLock lock(*this);
        const int i = getSlotFromID(servoID);
        if (i < 0)
            return;
        servo_data &d = servoData[i];

        // FeedBack() reads the whole position..current block into the library's
        // Mem[] in one transaction; Read*(-1) decodes from that cache. Passing the
        // real ID does a separate bus read per value (8 per servo), which kept
        // this task busy enough to starve the UI task on the same core.
        // Mode lies outside the cached block, so it is still read from the servo.
        // The bus lock spans FeedBack and the cached reads so another task's
        // transaction can't overwrite Mem[] in between.
        // The joint limits are not read back: the table (saved in NVS) is the source of truth.
        if (d.ServoType == STSERVOTYPE)
        {
            BusLock servoBus(Bus::Servo);
            if (st.FeedBack(servoID) != -1)
            {
                d.posRead = st.ReadPos(-1);
                d.speedRead = st.ReadSpeed(-1);
                d.loadRead = st.ReadLoad(-1);
                d.voltageRead = st.ReadVoltage(-1);
                d.currentRead = st.ReadCurrent(-1);
                d.temperRead = st.ReadTemper(-1);
                d.modeRead = st.ReadMode(servoID);
                d.failure = 0;
            }
        }
        else if (d.ServoType == SCSERVOTYPE)
        {
            BusLock servoBus(Bus::Servo);
            if (sc.FeedBack(servoID) != -1)
            {
                d.posRead = sc.ReadPos(-1);
                d.speedRead = sc.ReadSpeed(-1);
                d.loadRead = sc.ReadLoad(-1);
                d.voltageRead = sc.ReadVoltage(-1);
                d.currentRead = sc.ReadCurrent(-1);
                d.temperRead = sc.ReadTemper(-1);
                d.modeRead = sc.ReadMode(servoID);
                d.failure = 0;
            }
        }
    }

    void setServoMiddle(byte servoID)
    {
        DataLock lock(*this);
        const int InputIDIndex = getSlotFromID(servoID);
        if (InputIDIndex < 0)
            return;

        if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
        {
            st.CalibrationOfs(servoID);
        }
    }

    void setServoMode(byte servoID, byte InputMode)
    {
        DataLock lock(*this);
        const int InputIDIndex = getSlotFromID(servoID);
        if (InputIDIndex < 0)
            return;

        if (InputMode == 0)
        {
            if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
            {
                st.unLockEprom(servoID);
                st.writeWord(servoID, 11, 4095);
                st.writeByte(servoID, SMS_STS_MODE, InputMode);
                st.LockEprom(servoID);
            }
            else if (servoData[InputIDIndex].ServoType == SCSERVOTYPE)
            {
                sc.unLockEprom(servoID);
                sc.writeWord(servoID, SCSCL_MIN_ANGLE_LIMIT_L, SC_SERVO_MIN_DEFAULT);
                sc.writeWord(servoID, SCSCL_MAX_ANGLE_LIMIT_L, SC_SERVO_MAX_DEFAULT);
                sc.LockEprom(servoID);
            }
        }

        if (InputMode == 1 || InputMode == 2)
        {
            if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
            {
                st.unLockEprom(servoID);
                // st.writeWord(servoID, 11, 4095);
                st.writeByte(servoID, SMS_STS_MODE, InputMode);
                st.LockEprom(servoID);
            }
            // else if(ServoType[InputIDIndex] == SCSERVOTYPE){
            //   sc.unLockEprom(InputID);
            //   sc.writeWord(InputID, SCSCL_MIN_ANGLE_LIMIT_L, SC_SERVO_MIN_DEFAULT);
            //   sc.writeWord(InputID, SCSCL_MAX_ANGLE_LIMIT_L, 1003);
            //   sc.LockEprom(InputID);
            // }
        }

        else if (InputMode == 3)
        {
            if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
            {
                st.unLockEprom(servoID);
                st.writeByte(servoID, SMS_STS_MODE, InputMode);
                st.writeWord(servoID, 11, 0);
                st.LockEprom(servoID);
            }
            else if (servoData[InputIDIndex].ServoType == SCSERVOTYPE)
            {
                sc.unLockEprom(servoID);
                sc.writeWord(servoID, SCSCL_MIN_ANGLE_LIMIT_L, 0);
                sc.writeWord(servoID, SCSCL_MAX_ANGLE_LIMIT_L, 0);
                sc.LockEprom(servoID);
            }
        }
    }

    int setServoLimit(byte servoID, int min, int max)
    {
        int error = 0;
        if (min > max)
            return error;

        DataLock lock(*this);
        const int InputIDIndex = getSlotFromID(servoID);
        if (InputIDIndex < 0)
            return 0;

        if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
        {
            st.unLockEprom(servoID);
            error = st.writeWord(servoID, SCSCL_MIN_ANGLE_LIMIT_L, min);
            error = st.writeWord(servoID, SCSCL_MAX_ANGLE_LIMIT_L, max);
            st.LockEprom(servoID);
        }
        else if (servoData[InputIDIndex].ServoType == SCSERVOTYPE)
        {
            sc.unLockEprom(servoID);
            error = sc.writeWord(servoID, SCSCL_MIN_ANGLE_LIMIT_L, min);
            error = sc.writeWord(servoID, SCSCL_MAX_ANGLE_LIMIT_L, max);
            sc.LockEprom(servoID);
        }
        return error;
    }

    // Pings one bus ID. Returns the servo type (SCSERVOTYPE / STSERVOTYPE) of
    // whatever answered, or -1 if nothing did. Leaves the tracked-servo table
    // alone, so it is safe for scanning. A silent ID costs the library's
    // IOTimeOut; call it from a task that can afford that.
    int probe(uint8_t id)
    {
        if (!_initialized)
            return -1;
        if (st.Ping(id) == -1)
            return -1;
        return st.readByte(id, 3);
    }

    // Changes the bus ID of the servo answering at oldId to newId (0..SERVO_MAX_ID) and keeps
    // the slot table in step: the slot that held oldId holds newId, and the new list is saved.
    // Works on a servo that was not in the table too.
    // INVALID_PARAM: bad or identical ID.  ERROR: newId is taken, oldId doesn't
    // answer, or the write didn't take.
    return_codes_t setID(uint8_t oldId, uint8_t newId)
    {
        if (!_initialized)
            return ERROR;
        if (oldId > SERVO_MAX_ID || newId > SERVO_MAX_ID || oldId == newId)
            return INVALID_PARAM;

        int type = probe(oldId);
        if (type != SCSERVOTYPE && type != STSERVOTYPE)
            return ERROR;
        if (probe(newId) != -1) // two servos on one ID would both answer
            return ERROR;

        if (type == STSERVOTYPE)
        {
            st.unLockEprom(oldId);
            st.writeByte(oldId, SMS_STS_ID, newId);
            st.LockEprom(newId); // it answers to the new ID from here on
        }
        else
        {
            sc.unLockEprom(oldId);
            sc.writeByte(oldId, SCSCL_ID, newId);
            sc.LockEprom(newId);
        }

        // Confirm by asking the new ID rather than trusting the write's ack
        // (a half-duplex bus can drop it).
        if (probe(newId) == -1)
            return ERROR;

        bool tableChanged = false;
        {
            DataLock lock(*this);
            for (int i = 0; i < MAX_SERVO_NUM; i++)
            {
                if (servoData[i].servoID == newId) // a slot waiting for a servo that was not on the bus
                {
                    servoData[i].servoID = -1;
                    servoData[i].ServoType = -1;
                    servoData[i].failure = 1;
                    tableChanged = true;
                }
            }
            const int idx = getSlotFromID(oldId);
            if (idx >= 0)
            {
                servoData[idx].servoID = newId;
                tableChanged = true;
            }
        }
        if (tableChanged)
            saveServoData(ServoSave::IDS);
        return SUCCESS;
    }

    void servoStop(byte servoID)
    {
        DataLock lock(*this);
        const int InputIDIndex = getSlotFromID(servoID);
        if (InputIDIndex < 0)
            return;

        if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
        {
            st.EnableTorque(servoID, 0);
            delay(10);
            st.EnableTorque(servoID, 1);
        }
        else if (servoData[InputIDIndex].ServoType == SCSERVOTYPE)
        {
            sc.EnableTorque(servoID, 0);
            delay(10);
            sc.EnableTorque(servoID, 1);
        }
    }

    void servoPWM(byte servoID, s16 PWM)
    {
        DataLock lock(*this);
        const int InputIDIndex = getSlotFromID(servoID);
        if (InputIDIndex < 0)
            return;

        if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
        {
            st.WritePWM(servoID, PWM);
        }
        else if (servoData[InputIDIndex].ServoType == SCSERVOTYPE)
        {
            sc.WritePWM(servoID, PWM);
        }
    }

    int servoTorque(byte servoID, u8 enableCMD)
    {
        DataLock lock(*this);
        int error = 0;

        const int InputIDIndex = getSlotFromID(servoID);
        if (InputIDIndex < 0)
            return -1;

        if (servoData[InputIDIndex].Torque_List != enableCMD)
            ZTRACE(ztrace::SERVO, "%s torque %s", slotLabel(InputIDIndex).c_str(), enableCMD ? "ON" : "OFF (free to move by hand)");

        if (servoData[InputIDIndex].ServoType == STSERVOTYPE)
        {
            error = st.EnableTorque(servoID, enableCMD);
        }
        else if (servoData[InputIDIndex].ServoType == SCSERVOTYPE)
        {
            error = sc.EnableTorque(servoID, enableCMD);
        }

        servoData[InputIDIndex].Torque_List = enableCMD;
        return error;
    }

    /*************************/
    /* SAVE / LOAD / CLEAR   */
    /*************************/
    // The per-servo setup that survives a reboot, kept in NVS, one array per kind with one
    // entry per slot (MAX_SERVO_NUM of them) in slot order (slot n is joint n, whatever its
    // bus ID):
    //   IDS     bus ID of each slot. This is also the servo order: which servo is in which slot.
    //   MINS    joint minimum, calibrated units
    //   MAXS    joint maximum, calibrated units
    //   INVERT  direction inverted
    //   CALS    calibration value (the offset Robot_Protocol works out in a calibration run)
    // Each operation is one function with a case per kind. The load functions check the whole
    // array before applying any of it, so a bad or missing save leaves the table unchanged.
    // setup() loads IDS itself, since the IDs decide which servos are found; Robot_Protocol
    // loads the rest.

    // An empty slot (no ID) is saved as this.
    static constexpr uint8_t NO_ID = 255;

    // NVS key for each kind, or nullptr for an unknown one.
    static const char *saveKey(ServoSave what)
    {
        switch (what)
        {
        case ServoSave::IDS:
            return "servo_ids";
        case ServoSave::MINS:
            return "servo_lmin";
        case ServoSave::MAXS:
            return "servo_lmax";
        case ServoSave::INVERT:
            return "servo_inv";
        case ServoSave::CALS:
            return "servo_cal";
        }
        return nullptr;
    }

    // Writes the table's current values of this kind to NVS. False if the write failed.
    bool saveServoData(ServoSave what)
    {
        const char *key = saveKey(what);
        if (!key)
            return false;
        bool saved = false;
        switch (what)
        {
        case ServoSave::IDS:
        {
            uint8_t v[MAX_SERVO_NUM];
            {
                DataLock lock(*this);
                for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                    v[i] = servoData[i].servoID < 0 ? NO_ID : (uint8_t)servoData[i].servoID;
            }
            saved = NVS::saveArray(key, v, MAX_SERVO_NUM);
            break;
        }
        case ServoSave::MINS:
        case ServoSave::MAXS:
        case ServoSave::CALS:
        {
            int16_t v[MAX_SERVO_NUM];
            {
                DataLock lock(*this);
                for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                    v[i] = what == ServoSave::MINS   ? servoData[i].minLimit
                           : what == ServoSave::MAXS ? servoData[i].maxLimit
                                                     : servoData[i].calibration;
            }
            saved = NVS::saveArray(key, v, MAX_SERVO_NUM);
            break;
        }
        case ServoSave::INVERT:
        {
            uint8_t v[MAX_SERVO_NUM];
            {
                DataLock lock(*this);
                for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                    v[i] = servoData[i].invertDir ? 1 : 0;
            }
            saved = NVS::saveArray(key, v, MAX_SERVO_NUM);
            break;
        }
        }
        ZTRACE(ztrace::SERVO, "servo data '%s' %s", key, saved ? "saved" : "SAVE FAILED");
        return saved;
    }

    // Applies what saveServoData() stored for this kind. False, table unchanged, if nothing is
    // saved or the saved array isn't valid. Loading IDS also pings each slot's servo again.
    // Limits saved by older firmware (keys servo_min / servo_max, joint slots only) are
    // picked up when the new keys are empty, and saved under the new ones.
    bool loadServoData(ServoSave what)
    {
        const char *key = saveKey(what);
        if (!key)
            return false;
        bool loaded = false;
        bool migrated = false;
        switch (what)
        {
        case ServoSave::IDS:
        {
            uint8_t v[MAX_SERVO_NUM];
            if (NVS::loadArray(key, v, MAX_SERVO_NUM) && setServoIds(v, MAX_SERVO_NUM) == SUCCESS)
            {
                rescanSlots(); // each slot's servo type belongs to its (new) ID
                loaded = true;
            }
            break;
        }
        case ServoSave::MINS:
        case ServoSave::MAXS:
        {
            int16_t v[MAX_SERVO_NUM];
            loaded = NVS::loadArray(key, v, MAX_SERVO_NUM);
            if (!loaded)
                loaded = migrated = loadLegacyLimits(what == ServoSave::MAXS, v);
            for (uint8_t i = 0; loaded && i < MAX_SERVO_NUM; i++)
                loaded = v[i] >= SC_SERVO_MIN_DEFAULT && v[i] <= ST_SERVO_MAX_DEFAULT;
            if (loaded)
            {
                DataLock lock(*this);
                for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                {
                    if (what == ServoSave::MINS)
                        servoData[i].minLimit = v[i];
                    else
                        servoData[i].maxLimit = v[i];
                }
            }
            break;
        }
        case ServoSave::CALS:
        {
            int16_t v[MAX_SERVO_NUM];
            if (NVS::loadArray(key, v, MAX_SERVO_NUM))
            {
                DataLock lock(*this);
                for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                    servoData[i].calibration = servoData[i].ServoType == STSERVOTYPE ? 0 : v[i]; // ST servos have none
                loaded = true;
            }
            break;
        }
        case ServoSave::INVERT:
        {
            uint8_t v[MAX_SERVO_NUM];
            if (NVS::loadArray(key, v, MAX_SERVO_NUM))
            {
                loaded = true;
                for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                    loaded = loaded && v[i] <= 1;
                if (loaded)
                {
                    DataLock lock(*this);
                    for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
                        servoData[i].invertDir = v[i] != 0;
                }
            }
            break;
        }
        }
        ZTRACE(ztrace::SERVO, "servo data '%s' %s", key, loaded ? (migrated ? "loaded from an older save" : "loaded") : "not loaded (nothing valid saved)");
        if (migrated)
            saveServoData(what);
        return loaded;
    }

    // Limits as older firmware saved them: keys servo_min / servo_max, MAX_SERVO_NUM - 2
    // entries for the joint slots (slot 3 up). The two wheel slots keep their current limits.
    // Fills `out` (MAX_SERVO_NUM entries); false if there is no such save.
    bool loadLegacyLimits(bool isMax, int16_t *out)
    {
        constexpr uint8_t FIRST_JOINT_INDEX = 2; // table index of slot 3
        int16_t legacy[MAX_SERVO_NUM - FIRST_JOINT_INDEX];
        if (!NVS::loadArray(isMax ? "servo_max" : "servo_min", legacy, MAX_SERVO_NUM - FIRST_JOINT_INDEX))
            return false;
        DataLock lock(*this);
        for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
            out[i] = i >= FIRST_JOINT_INDEX ? legacy[i - FIRST_JOINT_INDEX] : (isMax ? servoData[i].maxLimit : servoData[i].minLimit);
        return true;
    }

    // Erases the saved array of this kind and puts the table back to its default: MINS / MAXS
    // to the servo type's full range, INVERT off, CALS 0. IDS only forgets the saved list; the
    // IDs in use stay until the next boot goes back to the default ones.
    bool clearServoData(ServoSave what)
    {
        const char *key = saveKey(what);
        if (!key)
            return false;
        {
            DataLock lock(*this);
            for (uint8_t i = 0; i < MAX_SERVO_NUM; i++)
            {
                servo_data &s = servoData[i];
                const bool st = s.ServoType == STSERVOTYPE;
                switch (what)
                {
                case ServoSave::MINS:
                    s.minLimit = st ? ST_SERVO_MIN_DEFAULT : SC_SERVO_MIN_DEFAULT;
                    break;
                case ServoSave::MAXS:
                    s.maxLimit = st ? ST_SERVO_MAX_DEFAULT : SC_SERVO_MAX_DEFAULT;
                    break;
                case ServoSave::INVERT:
                    s.invertDir = false;
                    break;
                case ServoSave::CALS:
                    s.calibration = 0;
                    break;
                case ServoSave::IDS:
                    break;
                }
            }
        }
        const bool erased = NVS::erase(key);
        ZTRACE(ztrace::SERVO, "servo data '%s' cleared%s", key, erased ? "" : " (nothing was saved)");
        return erased;
    }

    // Puts these IDs in the table, one per slot in slot order (NO_ID = empty slot). Refuses
    // an ID out of range or used twice. In memory only; saveServoData(IDS) stores them.
    return_codes_t setServoIds(const uint8_t *ids, uint8_t count)
    {
        if (!ids || count > MAX_SERVO_NUM)
            return INVALID_PARAM;

        bool taken[SERVO_MAX_ID + 1] = {};
        for (uint8_t i = 0; i < count; i++)
        {
            if (ids[i] == NO_ID)
                continue;
            if (ids[i] > SERVO_MAX_ID || taken[ids[i]])
                return INVALID_PARAM;
            taken[ids[i]] = true;
        }

        DataLock lock(*this);
        for (uint8_t i = 0; i < count; i++)
            servoData[i].servoID = ids[i] == NO_ID ? -1 : ids[i];
        return SUCCESS;
    }

    // Pings the ID each slot holds and records what answered (type, mode, position); a slot
    // whose ID is silent is empty (ServoType -1). The table stays in slot order: slot n always
    // means joint n, whatever its bus ID.
    void rescanSlots()
    {
        DataLock lock(*this);
        for (int i = 0; i < _numberOfServos; i++)
        {
            servo_data &s = servoData[i];
            s.ServoType = -1;
            s.failure = 1;
            s.Torque_List = true;
            if (s.servoID < 0)
                continue;
            if (st.Ping(s.servoID) != -1)
            {
                s.ServoType = st.readByte(s.servoID, SCSCL_VERSION_L);
                s.posRead = st.ReadPos(s.servoID);
                const int mode = s.ServoType == STSERVOTYPE ? st.ReadMode(s.servoID) : sc.ReadMode(s.servoID);
                s.modeRead = mode < 0 ? 0 : mode;
                s.failure = 0;
            }
            delay(1);
        }
    }

    /***************************/
    /* ACCESS BY SERVO BUS ID  */
    /***************************/
    // These do the work, and carry the trace (CLI `trace servo`). The *At(slot) functions
    // further down are wrappers that look the slot's ID up and call these, so each action, and
    // its trace line, exists once. An ID that no tracked servo has is ignored (writes) or
    // answers -1 / false / 0 (reads). All are safe from any task.
    //
    // Calibration: every calibratable servo has a value (servoData[].calibration, 0 until
    // calibrated) that is added to each position written to it:  raw = position + calibration,
    // clamped to SC_SERVO_MIN_DEFAULT..SC_SERVO_MAX_DEFAULT. Reads (readPosition, feedback) are
    // raw. Servos not in position mode are written as given. This module only holds and applies
    // the values; Robot_Protocol runs a calibration and stores the values in NVS.
    //
    // Joint limits are in calibrated units. Every position written with writePosition() is
    // clamped to them before the calibration value is added. Raw writes are not limited.

    // Servo type (SCSERVOTYPE / STSERVOTYPE) of the servo with this ID, or -1.
    int servoType(uint8_t id) const
    {
        DataLock lock(*this);
        int i = getSlotFromID(id);
        return i < 0 ? -1 : servoData[i].ServoType;
    }

    // The servo is an SC servo in position mode: the kind that is calibrated and limited.
    bool isCalibratable(uint8_t id) const
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        return i >= 0 && servoData[i].ServoType == SCSERVOTYPE && servoData[i].modeRead == 0;
    }

    // The value added to positions written to the servo (0 if none).
    int16_t calibration(uint8_t id) const
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        return i < 0 ? 0 : servoData[i].calibration;
    }

    // Sets the servo's value from where its horn is now: position read - SC_SERVO_MID_DEFAULT,
    // so the horn has to be on the reference pose. In memory only; Robot_Protocol stores the
    // table. Only SC servos are calibrated; ignored for any other, or if the servo doesn't answer.
    void setCalibration(uint8_t id)
    {
        const int pos = readPosition(id); // a bus read: not under the data lock
        if (pos >= 0)
            storeCalibration(id, pos);
    }

    // Current RAW position read straight from the servo (calibration not removed), or -1 if it
    // didn't answer.
    int readPosition(uint8_t id)
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        if (i < 0)
            return -1;
        if (servoData[i].ServoType == STSERVOTYPE)
            return st.ReadPos(id);
        if (servoData[i].ServoType == SCSERVOTYPE)
            return sc.ReadPos(id);
        return -1;
    }

    // Current position in the units writePosition() takes (direction and calibration taken
    // off), or -1 if the servo didn't answer.
    int readCalibratedPosition(uint8_t id)
    {
        const int raw = readPosition(id);
        if (raw < 0)
            return -1;
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        return i < 0 ? -1 : fromRawPosition(servoData[i], raw);
    }

    // Stores the servo's joint limits in the servo and in the table.
    void setLimits(uint8_t id, int16_t minPos, int16_t maxPos)
    {
        if (minPos > maxPos)
            return;
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        if (i < 0)
            return;
        if (servoData[i].minLimit == minPos && servoData[i].maxLimit == maxPos)
            return;
        if (setServoLimit(id, minPos, maxPos))
        {
            ZTRACE(ztrace::SERVO, "%s joint limits %d..%d -> %d..%d", slotLabel(i).c_str(), servoData[i].minLimit,
                   servoData[i].maxLimit, minPos, maxPos);
            servoData[i].minLimit = minPos;
            servoData[i].maxLimit = maxPos;
        }
        else
        {
            ZTRACE(ztrace::SERVO, "%s joint limits %d..%d -> %d..%d FAILED", slotLabel(i).c_str(), servoData[i].minLimit,
                   servoData[i].maxLimit, minPos, maxPos);
        }
    }

    // The servo's joint limits, calibrated units (the full SC range if no servo has this ID).
    int16_t limitMin(uint8_t id) const
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        return i < 0 ? SC_SERVO_MIN_DEFAULT : servoData[i].minLimit;
    }

    int16_t limitMax(uint8_t id) const
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        return i < 0 ? SC_SERVO_MAX_DEFAULT : servoData[i].maxLimit;
    }

    // Writes pos (clamped to the servo's limits) + its calibration value. Joint targets,
    // Bottango and CLI/UI position sets all come through here.
    void writePosition(uint8_t id, int16_t pos, uint16_t speed = 1000, uint8_t acc = 0)
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        if (i < 0)
            return;
        const int16_t raw = toRawPosition(servoData[i], pos);
        traceWrite(i, pos, raw, speed);
        writeSlot(i, raw, speed, acc);
    }

    // Writes pos exactly as given, no limits or calibration value (holding a position that was
    // just read, calibration moves).
    void writeRawPosition(uint8_t id, int16_t pos, uint16_t speed, uint8_t acc)
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        if (i < 0)
            return;
        if (ztrace::enabled(ztrace::SERVO) && _tr[i].lastRaw != pos)
        {
            ZTRACE(ztrace::SERVO, "%s raw write %d (no limits/calibration) spd=%u", slotLabel(i).c_str(), pos, speed);
            _tr[i].lastRaw = _tr[i].lastLogged = pos;
            _tr[i].pend = false;
        }
        writeSlot(i, pos, speed, acc);
    }

    // Tells the servo to hold where it is now (so it doesn't jump back to its last goal when
    // torque comes on). With setCalibrationFromPose, also sets its calibration value from that
    // position (see setCalibration). False, nothing changed, if the servo didn't answer.
    bool holdPosition(uint8_t id, bool setCalibrationFromPose = false)
    {
        const int pos = readPosition(id);
        if (pos < 0)
            return false;
        writeRawPosition(id, (int16_t)pos, ServoInitSpeed_SC, ServoInitACC_SC);
        if (setCalibrationFromPose)
            storeCalibration(id, pos);
        return true;
    }

    // Constant-speed (wheel) command for an ST servo: signed speed in the servo's units, 0 =
    // stop, reversed for an inverted servo. The servo has to be in wheel mode
    // (setServoMode(id, 1)). No limits or calibration. Ignored for any other servo type.
    void writeWheel(uint8_t id, int16_t speed, uint8_t acc = 0)
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        if (i < 0 || servoData[i].ServoType != STSERVOTYPE)
            return;
        const int16_t out = servoData[i].invertDir ? (int16_t)-speed : speed;
        if (ztrace::enabled(ztrace::SERVO) && _tr[i].lastWheel != out)
        {
            ZTRACE(ztrace::SERVO, "%s wheel speed %d -> %d%s", slotLabel(i).c_str(), _tr[i].lastWheel, out,
                   out == 0 ? " (stopped)" : (out > 0 ? " (forward)" : " (reverse)"));
            _tr[i].lastWheel = out;
        }
        st.WriteSpe(id, out, acc);
    }

    /*********************/
    /* ACCESS BY SLOT    */
    /*********************/
    // Wrappers: each looks the slot's bus ID up and calls the by-ID function above. For the
    // robot protocol layer, which owns the slot names and joint limits. Slots are 1-based, in
    // the order of the default ID table, SERVO_SLOT_ID.

    // Number of servos found, and so the highest slot.
    uint8_t numberOfServos() const { return _numberOfServos; }

    // True while the Bottango driver owns the bus.
    bool pollingPaused() const { return _pollPaused; }

    // Bus ID of the servo in a slot, or -1.
    int servoIdAt(uint8_t slot) const
    {
        if (slot == 0 || slot > _numberOfServos)
            return -1;
        DataLock lock(*this);
        const int id = servoData[slot - 1].servoID;
        return (id < 0 || id > 255) ? -1 : id;
    }

    int servoTypeAt(uint8_t slot) const
    {
        const int id = servoIdAt(slot);
        return id < 0 ? -1 : servoType((uint8_t)id);
    }

    // A servo that can be calibrated is in the slot.
    bool calibratable(uint8_t slot) const
    {
        const int id = servoIdAt(slot);
        return id >= 0 && isCalibratable((uint8_t)id);
    }

    int16_t calibrationAt(uint8_t slot) const
    {
        const int id = servoIdAt(slot);
        return id < 0 ? 0 : calibration((uint8_t)id);
    }

    void setCalibrationAt(uint8_t slot)
    {
        const int id = servoIdAt(slot);
        if (id >= 0)
            setCalibration((uint8_t)id);
    }

    int readPositionAt(uint8_t slot)
    {
        const int id = servoIdAt(slot);
        return id < 0 ? -1 : readPosition((uint8_t)id);
    }

    int readCalibratedPositionAt(uint8_t slot)
    {
        const int id = servoIdAt(slot);
        return id < 0 ? -1 : readCalibratedPosition((uint8_t)id);
    }

    void setLimitsAt(uint8_t slot, int16_t minPos, int16_t maxPos)
    {
        const int id = servoIdAt(slot);
        if (id >= 0)
            setLimits((uint8_t)id, minPos, maxPos);
    }

    int16_t limitMinAt(uint8_t slot) const
    {
        const int id = servoIdAt(slot);
        return id < 0 ? SC_SERVO_MIN_DEFAULT : limitMin((uint8_t)id);
    }

    int16_t limitMaxAt(uint8_t slot) const
    {
        const int id = servoIdAt(slot);
        return id < 0 ? SC_SERVO_MAX_DEFAULT : limitMax((uint8_t)id);
    }

    void writePositionAt(uint8_t slot, int16_t pos, uint16_t speed, uint8_t acc)
    {
        const int id = servoIdAt(slot);
        if (id >= 0)
            writePosition((uint8_t)id, pos, speed, acc);
    }

    void writeRawPositionAt(uint8_t slot, int16_t pos, uint16_t speed, uint8_t acc)
    {
        const int id = servoIdAt(slot);
        if (id >= 0)
            writeRawPosition((uint8_t)id, pos, speed, acc);
    }

    bool holdPositionAt(uint8_t slot, bool setCalibrationFromPose = false)
    {
        const int id = servoIdAt(slot);
        return id >= 0 && holdPosition((uint8_t)id, setCalibrationFromPose);
    }

    void writeWheelAt(uint8_t slot, int16_t speed, uint8_t acc = 0)
    {
        const int id = servoIdAt(slot);
        if (id >= 0)
            writeWheel((uint8_t)id, speed, acc);
    }

    void torqueAt(uint8_t slot, bool on)
    {
        const int id = servoIdAt(slot);
        if (id >= 0)
            servoTorque((uint8_t)id, on);
    }

    // Servo type (SCSERVOTYPE / STSERVOTYPE) of the servo with this bus ID,
    // or -1 if it wasn't found at setup().
    // int servoTypeOf(uint8_t id) const
    // {
    //     DataLock lock(*this);
    //     for (int i = 0; i < _numberOfServos; i++)
    //     {
    //         if (servoData[i].servoID == id)
    //             return servoData[i].ServoType;
    //     }
    //     return -1;
    // }

    uint8_t get_found_servos(void)
    {
        DataLock lock(*this);
        return _numberOfServos;
    }

    // Bus ID held by the 0-based table index, or -1 (servoIdAt() takes the 1-based slot).
    int get_servo_id(uint8_t index)
    {
        if (index >= MAX_SERVO_NUM)
            return -1;
        DataLock lock(*this);
        return servoData[index].servoID;
    }

    // Bus ID of the n-th servo that answered (n = 0..get_found_servos()-1), in slot
    // order, or -1 if there is no such servo.
    int get_found_servo_id(uint8_t n)
    {
        DataLock lock(*this);
        for (int i = 0; i < _numberOfServos; i++)
        {
            if (servoData[i].ServoType == -1)
                continue;
            if (n-- == 0)
                return servoData[i].servoID;
        }
        return -1;
    }

    // The servoData[] index (slot - 1) of the servo with this bus ID, or -1 if no slot has it.
    int getSlotFromID(uint8_t servoID) const
    {
        DataLock lock(*this);

        for (int i = 0; i < _numberOfServos; i++)
        {
            if (servoData[i].servoID == servoID)
            {
                return i;
            }
        }
        return -1;
    }

    struct Feedback
    {
        int16_t pos;
        int16_t speed;
        int16_t load;
        uint8_t voltage;
        int16_t current;
        int16_t temp;
        int16_t mode;
    };

    // Most recently cached feedback for servo `id` (as of the last
    // getFeedBack() call for that id, made every update()). False if `id`
    // isn't one of the currently-tracked servoData[] slots.
    bool get_feedback(uint8_t id, Feedback &out) const
    {
        DataLock lock(*this);
        for (int i = 0; i < _numberOfServos; i++)
        {
            if (servoData[i].servoID == id)
            {
                out.pos = servoData[i].posRead;
                out.speed = servoData[i].speedRead;
                out.load = servoData[i].loadRead;
                out.voltage = servoData[i].voltageRead;
                out.current = servoData[i].currentRead;
                out.temp = servoData[i].temperRead;
                out.mode = servoData[i].modeRead;
                return true;
            }
        }
        return false;
    }

    // protected:

    // return_codes_t onCommand(uint16_t id, const Value &in, Value &out) override
    // {
    //     (void)out;
    //     if (!_initialized)
    //         return ERROR;

    //     uint8_t servoId = (uint8_t)(id >> 8);
    //     if (indexOf(servoId) < 0)
    //         return INVALID_PARAM;

    //     switch ((ServoCmd)(id & 0xFF))
    //     {
    //     case ServoCmd::Stop:
    //         servoStop(servoId);
    //         return SUCCESS;
    //     case ServoCmd::SetMiddle:
    //         setMiddle(servoId);
    //         return SUCCESS;
    //     case ServoCmd::SetId:
    //         return setID(servoId, (byte)in.asInt()) == 0 ? SUCCESS : ERROR;
    //     default:
    //         return NOT_SUPPORTED;
    //     }
    // }

private:
    // volatile bool _servoOverrideInd = false;
    uint8_t _numberOfServos = 0;

    // int MAX_MIN_OFFSET = 30;
    // int foundServos = 0;
    volatile bool _pollPaused = false;

    // === SC Servo === TypeNum:5
    float ServoDigitalRange_SC = SC_SERVO_MAX_DEFAULT;
    float ServoAngleRange_SC = 210.0;
    float ServoDigitalMiddle_SC = SC_SERVO_MID_DEFAULT;

    // === ST Servo === TypeNum:9
    float ServoDigitalRange_ST = 4095.0;
    float ServoAngleRange_ST = 360.0;
    float ServoDigitalMiddle_ST = 2047.0;

    servo_data servoData[MAX_SERVO_NUM];

    // The raw position to send for a calibrated one.
    //  SC servo in position mode: clamped to the joint limits, mirrored if the direction is
    //    inverted, plus the calibration value, kept on the bus's SC range.
    //  ST servo: only mirrored if inverted, on the ST range (no limits, no calibration).
    //  Anything else (not in position mode): as given.
    static int16_t toRawPosition(const servo_data &s, int16_t pos)
    {
        if (s.ServoType == STSERVOTYPE)
        {
            const int v = constrain((int)pos, ST_SERVO_MIN_DEFAULT, ST_SERVO_MAX_DEFAULT);
            return (int16_t)(s.invertDir ? ST_SERVO_MAX_DEFAULT - v : v);
        }
        if (s.ServoType != SCSERVOTYPE || s.modeRead != 0)
            return pos;
        if (pos < s.minLimit)
            pos = s.minLimit;
        else if (pos > s.maxLimit)
            pos = s.maxLimit;
        if (s.invertDir)
            pos = (int16_t)(SC_SERVO_MAX_DEFAULT - pos);
        const int v = (int)pos + s.calibration;
        return (int16_t)(v < SC_SERVO_MIN_DEFAULT ? SC_SERVO_MIN_DEFAULT : (v > SC_SERVO_MAX_DEFAULT ? SC_SERVO_MAX_DEFAULT : v));
    }

    // The reverse of toRawPosition(): a raw position read from the servo, in the units
    // writePosition() takes.
    static int16_t fromRawPosition(const servo_data &s, int raw)
    {
        if (s.ServoType == STSERVOTYPE)
            return (int16_t)(s.invertDir ? ST_SERVO_MAX_DEFAULT - raw : raw);
        int v = raw;
        if (s.ServoType == SCSERVOTYPE && s.modeRead == 0)
        {
            v -= s.calibration;
            if (s.invertDir)
                v = SC_SERVO_MAX_DEFAULT - v;
            v = constrain(v, SC_SERVO_MIN_DEFAULT, SC_SERVO_MAX_DEFAULT);
        }
        return (int16_t)v;
    }

    // Sets the calibration of the SC servo with this ID from a raw position read from it.
    void storeCalibration(uint8_t id, int pos)
    {
        DataLock lock(*this);
        const int i = getSlotFromID(id);
        if (i < 0 || servoData[i].ServoType != SCSERVOTYPE)
            return;
        const int16_t value = (int16_t)(pos - SC_SERVO_MID_DEFAULT);
        if (servoData[i].calibration != value)
            ZTRACE(ztrace::SERVO, "%s calibration %d -> %d", slotLabel(i).c_str(), servoData[i].calibration, value);
        servoData[i].calibration = value;
    }

    // ------------------------------------------------------------------
    // Trace (CLI `trace servo`). Reports changes only: a new target, a limit entered or left,
    // a calibration step. A target that keeps moving (a joystick sweep) is shown at most once
    // per SERVO_TRACE_MIN_MS per servo, and the last value of the sweep is always shown.
    // ------------------------------------------------------------------
    static constexpr uint32_t SERVO_TRACE_MIN_MS = 100;

    struct TraceSlot
    {
        int lastRaw = INT_MIN;    // last target seen; unchanged targets are not reported
        int lastLogged = INT_MIN; // last target printed, the "from" of the next line
        int8_t limit = 0;         // -1 at the min limit, +1 at the max limit, 0 inside
        bool pend = false;        // a change is waiting for its turn to print
        uint32_t lastMs = 0;
        int16_t req = 0, raw = 0;
        uint16_t spd = 0;
        int16_t lastWheel = 0;
    };
    TraceSlot _tr[MAX_SERVO_NUM];
    bool _trWasOn = false;
    const char *const *_slotNames = nullptr;

    // "Arm Extension Right (slot 5, id 5)". `index` is the 0-based servoData[] index; the slot
    // number shown is the 1-based one callers use.
    String slotLabel(uint8_t index) const
    {
        char b[64];
        snprintf(b, sizeof(b), "%s (slot %u, id %d)", _slotNames && _slotNames[index] ? _slotNames[index] : "servo", index + 1,
                 servoData[index].servoID);
        return String(b);
    }

    // Caller holds the data lock.
    void traceEmit(uint8_t slot, uint32_t now)
    {
        TraceSlot &t = _tr[slot];
        char from[12] = "?";
        if (t.lastLogged != INT_MIN)
            snprintf(from, sizeof(from), "%d", t.lastLogged);
        ZTRACE(ztrace::SERVO, "%s write %s -> %d (req=%d cal=%+d) spd=%u", slotLabel(slot).c_str(), from, (int)t.raw, (int)t.req,
               (int)servoData[slot].calibration, (unsigned)t.spd);
        t.lastLogged = t.raw;
        t.lastMs = now;
        t.pend = false;
    }

    // Caller holds the data lock. req is the calibrated position asked for, raw what goes on the bus.
    void traceWrite(uint8_t slot, int16_t req, int16_t raw, uint16_t speed)
    {
        if (!ztrace::enabled(ztrace::SERVO))
            return;
        const servo_data &s = servoData[slot];
        TraceSlot &t = _tr[slot];

        int8_t lim = 0;
        bool beyond = false;
        if (s.ServoType == SCSERVOTYPE)
        {
            if (req <= s.minLimit)
            {
                lim = -1;
                beyond = req < s.minLimit;
            }
            else if (req >= s.maxLimit)
            {
                lim = 1;
                beyond = req > s.maxLimit;
            }
        }
        if (lim != t.limit)
        {
            if (lim)
                ZTRACE(ztrace::SERVO, "%s HIT %s LIMIT (req=%d, limit=%d%s)", slotLabel(slot).c_str(), lim < 0 ? "MIN" : "MAX", req,
                       lim < 0 ? s.minLimit : s.maxLimit, beyond ? ", request clamped" : "");
            else
                ZTRACE(ztrace::SERVO, "%s left the %s limit", slotLabel(slot).c_str(), t.limit < 0 ? "MIN" : "MAX");
            t.limit = lim;
        }

        if (raw == t.lastRaw)
            return;
        t.lastRaw = raw;
        t.req = req;
        t.raw = raw;
        t.spd = speed;
        const uint32_t now = millis();
        if (now - t.lastMs >= SERVO_TRACE_MIN_MS || t.lastLogged == INT_MIN)
            traceEmit(slot, now);
        else
            t.pend = true;
    }

    // Prints targets that were held back by the rate limit. Called every update().
    void traceFlush()
    {
        if (!ztrace::enabled(ztrace::SERVO))
        {
            if (_trWasOn)
            {
                _trWasOn = false;
                DataLock lock(*this);
                for (uint8_t i = 0; i < _numberOfServos; i++)
                    _tr[i] = TraceSlot();
            }
            return;
        }
        _trWasOn = true;
        const uint32_t now = millis();
        DataLock lock(*this);
        for (uint8_t i = 0; i < _numberOfServos; i++)
        {
            if (_tr[i].pend && now - _tr[i].lastMs >= SERVO_TRACE_MIN_MS)
                traceEmit(i, now);
        }
    }

    // Caller holds the data lock.
    void writeSlot(uint8_t slot, int16_t raw, uint16_t speed, uint8_t acc)
    {
        const servo_data &s = servoData[slot];
        if (s.ServoType == STSERVOTYPE)
            st.WritePosEx(s.servoID, raw, speed, acc);
        else if (s.ServoType == SCSERVOTYPE)
            sc.WritePos(s.servoID, raw, speed, acc);
    }

    // Torque for a servoData[] slot directly (servoTorque() looks the servo up by ID).
    // Caller holds the data lock.
    // void setTorqueSlot(uint8_t slot, bool on)
    // {
    //     const servo_data &s = servoData[slot];
    //     if (s.ServoType == STSERVOTYPE)
    //         st.EnableTorque(s.servoID, on ? 1 : 0);
    //     else if (s.ServoType == SCSERVOTYPE)
    //         sc.EnableTorque(s.servoID, on ? 1 : 0);
    // }
};