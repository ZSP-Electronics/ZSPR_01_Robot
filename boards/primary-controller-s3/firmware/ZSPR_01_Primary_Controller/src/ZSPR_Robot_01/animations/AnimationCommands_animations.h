// Generated from: AnimationCommands.json (animation data only)
#pragma once
#include <stdint.h>
#include <stddef.h>

// One row = one Bottango 'sC' curve command. Column order:
enum {
  CMD_ID,          // motor identifier
  CMD_START_MS,    // curve start time, ms
  CMD_DURATION_MS, // curve duration, ms
  CMD_START_MOVE,  // start movement
  CMD_START_TAN_X, // start control point X (ms, >= 0)
  CMD_START_TAN_Y, // start control point Y (relative to start movement)
  CMD_END_MOVE,    // end movement
  CMD_END_TAN_X,   // end control point X (ms, <= 0)
  CMD_END_TAN_Y,   // end control point Y (relative to end movement)
  ANIM_CMD_COLS
};

typedef struct {
  const char *name;
  uint32_t hash;                           // FNV-1a 32-bit of name
  const int32_t (*commands)[ANIM_CMD_COLS]; uint16_t numCommands;
  const int32_t (*loops)[ANIM_CMD_COLS];    uint16_t numLoops;
} Animation;

// ---- 'Arm Extension'  hash 0x58D4BC58  (AnimationCommands.json) ----
static const int32_t arm_extension_commands[3][ANIM_CMD_COLS] = {
  {8, 0, 667, 4100, 239, -302, 2048, -238, 331},
  {9, 0, 667, 4100, 239, 301, 6144, -238, -330},
  {12, 0, 667, 4100, 222, 0, 4100, -222, 0},
};
static const int32_t arm_extension_loops[3][ANIM_CMD_COLS] = {
  {8, 1000, 500, 2048, 244, 244, 4100, -244, -241},
  {9, 1000, 500, 6144, 244, -243, 4100, -244, 240},
  {12, 1000, 500, 4100, 167, 0, 4100, -167, 0},
};

// ---- 'Arm Retraction'  hash 0xDA892C1E  (AnimationCommands.json) ----
static const int32_t arm_retraction_commands[3][ANIM_CMD_COLS] = {
  {8, 0, 667, 2048, 239, 302, 4100, -238, -331},
  {9, 0, 667, 6144, 239, -301, 4100, -238, 330},
  {12, 0, 667, 4100, 222, 0, 4100, -222, 0},
};
static const int32_t arm_retraction_loops[3][ANIM_CMD_COLS] = {
  {8, 1000, 500, 4100, 244, -244, 2048, -244, 241},
  {9, 1000, 500, 4100, 244, 243, 6144, -244, -240},
  {12, 1000, 500, 4100, 167, 0, 4100, -167, 0},
};

// ---- 'Waving'  hash 0x3EAE5C07  (AnimationCommands.json) ----
static const int32_t waving_commands[45][ANIM_CMD_COLS] = {
  {7, 0, 67, 4171, 34, -173, 3435, -20, 279},
  {5, 0, 267, 4100, 89, 0, 4100, -89, 0},
  {6, 0, 267, 4100, 89, 0, 4100, -89, 0},
  {12, 0, 267, 4100, 101, -334, 2737, -105, 278},
  {9, 0, 267, 6144, 91, 156, 6902, -90, -229},
  {8, 0, 267, 2048, 89, 0, 2048, -89, 0},
  {11, 0, 267, 4100, 100, 319, 5460, -100, -330},
  {7, 67, 200, 3378, 59, -1086, 2, -103, 831},
  {11, 267, 400, 5460, 138, -162, 4595, -138, 160},
  {6, 267, 400, 4100, 133, 0, 4100, -133, 0},
  {5, 267, 400, 4100, 133, 0, 4100, -133, 0},
  {12, 267, 200, 2737, 67, 3, 2757, -67, -5},
  {9, 267, 200, 6911, 66, 138, 7168, -68, -28},
  {7, 267, 1233, 0, 411, 0, 0, -411, 0},
  {8, 267, 200, 2048, 67, 0, 2048, -67, 0},
  {8, 467, 200, 2048, 67, 0, 2048, -67, 0},
  {9, 467, 200, 7168, 88, -155, 6145, -73, 359},
  {12, 467, 200, 2758, 74, 181, 3619, -74, -190},
  {5, 667, 166, 4100, 55, 0, 4100, -55, 0},
  {6, 667, 166, 4100, 55, 0, 4100, -55, 0},
  {11, 667, 166, 4595, 66, 300, 5827, -63, -351},
  {9, 667, 166, 6145, 60, 370, 7168, -75, -208},
  {8, 667, 166, 2048, 55, 0, 2048, -55, 0},
  {12, 667, 166, 3619, 66, -305, 2367, -63, 358},
  {9, 833, 167, 7168, 75, -172, 6145, -56, 414},
  {8, 833, 167, 2048, 56, 0, 2048, -56, 0},
  {12, 833, 167, 2366, 58, 109, 2863, -58, -128},
  {6, 833, 167, 4100, 56, 0, 4100, -56, 0},
  {5, 833, 167, 4100, 56, 0, 4100, -56, 0},
  {11, 833, 167, 5827, 58, -110, 5324, -58, 130},
  {11, 1000, 167, 5324, 57, -78, 4961, -57, 92},
  {9, 1000, 167, 6145, 60, 373, 7168, -76, -205},
  {5, 1000, 167, 4100, 56, 0, 4100, -56, 0},
  {6, 1000, 167, 4100, 56, 0, 4100, -56, 0},
  {12, 1000, 167, 2864, 57, 79, 3229, -57, -93},
  {8, 1000, 167, 2048, 56, 0, 2048, -56, 0},
  {5, 1167, 166, 4100, 55, 0, 4100, -55, 0},
  {6, 1167, 166, 4100, 55, 0, 4100, -55, 0},
  {11, 1167, 166, 4960, 62, -198, 4100, -60, 236},
  {12, 1167, 166, 3230, 62, 200, 4100, -60, -239},
  {9, 1167, 166, 7168, 75, -172, 6145, -55, 420},
  {8, 1167, 166, 2048, 55, 0, 2048, -55, 0},
  {7, 1500, 33, 1, 11, 75, 225, -11, -75},
  {7, 1533, 134, 276, 54, 806, 2779, -41, -855},
  {7, 1667, 100, 2832, 24, 479, 4225, -52, -300},
};
static const int32_t waving_loops[1][ANIM_CMD_COLS] = {
  {7, 5000, 12, 4100, 6, 0, 4172, -6, 0},
};

static const Animation animations[] = {
  {"Arm Extension", 0x58D4BC58u, arm_extension_commands, 3, arm_extension_loops, 3},
  {"Arm Retraction", 0xDA892C1Eu, arm_retraction_commands, 3, arm_retraction_loops, 3},
  {"Waving", 0x3EAE5C07u, waving_commands, 45, waving_loops, 1},
};
#define NUM_ANIMATIONS (sizeof(animations)/sizeof(animations[0]))
