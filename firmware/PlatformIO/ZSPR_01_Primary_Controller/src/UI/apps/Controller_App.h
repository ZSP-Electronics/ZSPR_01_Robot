#pragma once

#include "../UI_Base.h"
#include "../widgets/UI_GamepadWidgets.h"

// Controller: an on-screen master controller. It writes Robot_Protocol::cInput, the same
// generic input a physical controller would, so the robot responds exactly as it would to a
// gamepad (see Robot_Protocol::mapController for the layout):
//
//   [ L2 trigger ]                         [ R2 trigger ]
//   [ L1 ]                                 [ R1 ]
//                  [Select] [Start] [Y: Rev]
//     (left stick)                        (right stick)
//
//   Select / Start   previous / next mode: Drive, Arms, Ears (the current mode is shown at the top)
//   Drive mode       left stick treads, right stick waist
//   Arms mode        L1 / R1 toggle the left / right arm; left / right stick = left / right arm
//   Ears mode        left / right stick up-down = left / right ear
//   L2 / R2          left / right tread forward in every mode; Y: Rev reverses them
//
// Leaving the app (Home) releases every control and returns the robot to its default pose:
// treads stopped, waist level, arms retracted, ears centred, Drive mode.
class Controller_App : public UI_Base
{
public:
    Controller_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, "Control", {163, 262}) {}

protected:
    void onStart() override;
    void onEnter() override;
    void onExit() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    void releaseInputs(); // every cInput field to rest

    // Layout for the round 480x480 panel (see UITest_App.h): every corner within ~230 px of the
    // centre; Home button at y 416..456. "Control" at scale 3 is 126 px wide; x = 240 - 126/2.
    zgfx::Label _title{{177, 40, 126, 24}, "Control", ui_color::TextTitle, ui_color::Background, 3};
    zgfx::Label _mode{{120, 68, 240, 16}, "Mode: Drive", ui_color::TextHighlight, ui_color::Background, 2};

    UI_Trigger _l2{{75, 98, 120, 36}, "L2"};
    UI_Trigger _r2{{285, 98, 120, 36}, "R2"};
    zgfx::Button _l1{{75, 140, 120, 36}, "L1"};
    zgfx::Button _r1{{285, 140, 120, 36}, "R1"};

    zgfx::Button _select{{196, 190, 88, 34}, "Select"};
    zgfx::Button _start{{196, 232, 88, 34}, "Start"};
    zgfx::Button _reverse{{196, 274, 88, 34}, "Y: Rev"};

    UI_Joystick _leftStick{{40, 232, 150, 150}};
    UI_Joystick _rightStick{{290, 232, 150, 150}};

    int _shownMode = -1;
};
