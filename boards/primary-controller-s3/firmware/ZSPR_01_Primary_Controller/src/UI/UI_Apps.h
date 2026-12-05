#pragma once

#include "UI_Home.h"

// ---------------------------------------------------------------------------
// App declarations: the one place that says which apps exist.
//
// To add an app:
//   1. Create UI/apps/My_App.h/.cpp with a class derived from UI_Base. Its
//      constructor passes the app's name and the icon's top-left position on the
//      overlay:   My_App(HAL_Robot_Module &r, Robot_Protocol &p) : UI_Base(r, p, "Name", {x, y})
//      The icon is 64x64: paint it in drawIcon(), or return a ready-made RGB565
//      array from icon().
//   2. #include it below and add one UI_APP(...) line to UI_APP_LIST.
//
// The home screen's overlay (swipe up on the robot face) shows each app's
// icon and name at its position; tapping it switches to the app, and the app's
// Home button returns to the face.
//
// Positions: the panel is 480x480 and round (only the circle of radius 240 is
// visible). An icon tile is about 72 px wide and 100 px tall counting its name,
// so keep tiles inside a ~225 px radius of (240,240). Icon top-lefts for a
// 4-across row centred on the screen: x = 73, 163, 253, 343. Rows are 112 px apart: the
// first at y = 150, the second at y = 262 (x = 73 is the first column of the second row).
// ---------------------------------------------------------------------------

#include "apps/Animations_App.h"
#include "apps/Bottango_App.h"
#include "apps/Calibration_App.h"
#include "apps/Controller_App.h"
#include "apps/JointLimits_App.h"
#include "apps/ServoConfig_App.h"
#include "apps/ServoId_App.h"
#include "apps/UITest_App.h"

// X(ClassName). Each row of the launcher holds four apps: the first four are on the top
// row, the next on the row below (see the icon positions in UI_Apps.h's header comment).
#define UI_APP_LIST(X)     X(UITest_App)          X(ServoId_App)         X(ServoConfig_App)     X(JointLimits_App)     X(Bottango_App)     X(Calibration_App)     X(Controller_App)     X(Animations_App)

// Creates every app in the list and registers it with the home screen. Returns the
// number registered. The apps live for the life of the program.
uint8_t ui_register_apps(HAL_Robot_Module &robot, Robot_Protocol &procedure, UI_Home &home);
