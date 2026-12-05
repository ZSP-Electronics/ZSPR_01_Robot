#pragma once
#include <hardware_config.h>

#define ZSPR_ROBOT_01_S3 1
// #define ZSPR_ROBOT_01_P4 1

#if (ZSPR_ROBOT_01_S3 + ZSPR_ROBOT_01_P4) > 1
#error "Only one of ZSPR_ROBOT_01_S3 or ZSPR_ROBOT_01_P4 can be defined"
#endif

#define OPTION_READ_LIMITS_FROM_MEM 1
// ---------------------------------------------------------------------------
// ZSPR-01 joint table. A "slot" is an index into the servo module's table; the order is
// that of the tables below.
// ---------------------------------------------------------------------------
#define ST_SERVO_ID_LEFT 1
#define ST_SERVO_ID_RIGHT 2
#define FR_SERVO_ID 3   // Front Right
#define FL_SERVO_ID 4   // Front Left
#define AER_SERVO_ID 5  // Arm Extension Right
#define ASR_SERVO_ID 6  // Arm Shoulder Right
#define ARR_SERVO_ID 7  // Arm Rotate Right
#define AEL_SERVO_ID 8  // Arm Extension Left
#define ASL_SERVO_ID 9  // Arm Shoulder Left
#define ARL_SERVO_ID 10 // Arm Rotate Left
#define EAR_SERVO_ID 11 // Eye Arm Right
#define EAL_SERVO_ID 12 // Eye Arm Left

#define MAX_SERVO_NUM 12

// Slot (servoData[] index) of each joint, same order as SERVO_SLOT_ID. Code that drives a
// joint uses its slot; the servo module supplies the ID from servoData[slot].servoID.
enum ServoSlot : uint8_t
{
    SLOT_ST_LEFT = 1,
    SLOT_ST_RIGHT,
    SLOT_FR, // Front Right
    SLOT_FL, // Front Left
    SLOT_AER,
    SLOT_ASR,
    SLOT_ARR,
    SLOT_AEL,
    SLOT_ASL,
    SLOT_ARL,
    SLOT_EAR,
    SLOT_EAL,
};

// Default bus ID of each slot; handed to Servo_Module, which replaces them with a saved
// list when one exists.
static constexpr uint8_t SERVO_SLOT_ID[MAX_SERVO_NUM] = {
    ST_SERVO_ID_LEFT,
    ST_SERVO_ID_RIGHT,
    FR_SERVO_ID,
    FL_SERVO_ID,
    AER_SERVO_ID,
    ASR_SERVO_ID,
    ARR_SERVO_ID,
    AEL_SERVO_ID,
    ASL_SERVO_ID,
    ARL_SERVO_ID,
    EAR_SERVO_ID,
    EAL_SERVO_ID,
};

// Name of each slot (UI screens, CLI trace). Same order as SERVO_SLOT_ID.
static constexpr const char *SERVO_SLOT_NAME[MAX_SERVO_NUM] = {
    "ST Left",             // ST_SERVO_ID_LEFT
    "ST Right",            // ST_SERVO_ID_RIGHT
    "Front Right",         // FR_SERVO_ID
    "Front Left",          // FL_SERVO_ID
    "Arm Extension Right", // AER_SERVO_ID
    "Arm Shoulder Right",  // ASR_SERVO_ID
    "Arm Rotate Right",    // ARR_SERVO_ID
    "Arm Extension Left",  // AEL_SERVO_ID
    "Arm Shoulder Left",   // ASL_SERVO_ID
    "Arm Rotate Left",     // ARL_SERVO_ID
    "Ear Arm Right",       // EAR_SERVO_ID
    "Ear Arm Left",        // EAL_SERVO_ID
};