#pragma once

#include "../UI_Base.h"
#include "../widgets/UI_Controls.h"

// Manual control of the robot from the touch screen, laid out like an Xbox controller:
// triggers and bumpers along the top, left stick and D-pad on the left, face buttons and
// right stick on the right, Select / Start in the middle.
//
// Every control feeds one Master_Controller that is handed to Robot_Protocol::manual each
// frame (Manual_Operation::setInput()), so the robot reacts exactly as it would to a real
// pad: left stick drives the treads, right stick tilts the waist pivots, R1 / L1 extend the
// arms, R2 / L2 set how far, D-pad left / right rotates them. A, B, X, Y, Start, Select,
// L3 and R3 are carried in the state but have no robot function yet.
//
// The pad is released (treads stop, arms retract) when the app is left, and does nothing
// while an animation plays or something else (Bottango, calibration) owns the servos.
class Controller_App : public UI_Base
{
public:
    Controller_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, "Controller", {253, 262}) {}

protected:
    void onStart() override;
    void onEnter() override;
    void onExit() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    // Layout for the round 480x480 panel (see UITest_App.h): every corner within ~230 px of
    // the centre; Home button at y 416..456.
    UI_Trigger _l2{{135, 44, 95, 30}, "L2"};
    UI_Trigger _r2{{250, 44, 95, 30}, "R2"};
    zgfx::Button _l1{{110, 80, 110, 30}, "L1"};
    zgfx::Button _r1{{260, 80, 110, 30}, "R1"};

    UI_Joystick _ls{{90, 125, 100, 100}};
    zgfx::Button _l3{{120, 228, 40, 22}, "L3"};

    zgfx::Button _dUp{{173, 248, 34, 34}, "^"};
    zgfx::Button _dLeft{{138, 283, 34, 34}, "<"};
    zgfx::Button _dRight{{208, 283, 34, 34}, ">"};
    zgfx::Button _dDown{{173, 318, 34, 34}, "v"};

    zgfx::Button _y{{335, 125, 40, 40}, "Y"};
    zgfx::Button _x{{295, 165, 40, 40}, "X"};
    zgfx::Button _b{{375, 165, 40, 40}, "B"};
    zgfx::Button _a{{335, 205, 40, 40}, "A"};

    zgfx::Button _select{{198, 170, 40, 26}, "Sel"};
    zgfx::Button _start{{242, 170, 40, 26}, "Start"};

    UI_Joystick _rs{{255, 260, 90, 90}};
    zgfx::Button _r3{{280, 354, 40, 22}, "R3"};

    zgfx::Label _status{{120, 384, 240, 16}, "", ui_color::TextLabel, ui_color::Background, 2};
};
