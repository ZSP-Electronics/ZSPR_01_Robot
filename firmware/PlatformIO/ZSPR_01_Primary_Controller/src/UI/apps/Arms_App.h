#pragma once

#include "../UI_Base.h"
#include "../widgets/UI_Slider.h"

// Arms: a button that extends both arms and, once they are out, retracts them (the arms start
// retracted, so the button first reads "Extend Arms"; it always names the next action), and a
// slider for each waist pivot (left and right front motors).
//
// The toggle drives the arms through the generic controller input: it sets cInput.but_R1 /
// but_L1, which Robot_Protocol::controlArms() turns into extend / retract. The sliders
// move the pivots directly: the knob's value is the pivot's position in calibrated units
// and goes to setJointTarget().
class Arms_App : public UI_Base
{
public:
    // Slider range either side of SC_SERVO_MID_DEFAULT, and the step the knob moves in.
    static constexpr int PIVOT_RANGE = WAIST_PIVOT_RANGE;
    static constexpr int PIVOT_STEP = 5;

    Arms_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, "Arms", {163, 262}) {}

protected:
    void onStart() override;
    void onEnter() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    bool _extended = false;

    void setExtended(bool on);
    static void s_toggled(void *self);
    static void s_leftMoved(void *self, int32_t value);
    static void s_rightMoved(void *self, int32_t value);

    // Layout for the round 480x480 panel (see UITest_App.h): every corner within 230 px of the
    // centre; Home button at y 416..456. "Arms" at scale 3 is 72 px wide; x = 240 - 72/2.
    zgfx::Label _title{{204, 48, 72, 24}, "Arms", ui_color::TextTitle, ui_color::Background, 3};
    zgfx::Button _toggle{{95, 100, 290, 56}, "Extend Arms"};

    zgfx::Label _leftLabel{{70, 188, 340, 16}, "Left pivot", ui_color::TextLabel, ui_color::Background, 2};
    UI_Slider _left{{70, 212, 340, 40}, SC_SERVO_MID_DEFAULT - PIVOT_RANGE, SC_SERVO_MID_DEFAULT + PIVOT_RANGE, PIVOT_STEP, SC_SERVO_MID_DEFAULT};

    zgfx::Label _rightLabel{{70, 276, 340, 16}, "Right pivot", ui_color::TextLabel, ui_color::Background, 2};
    UI_Slider _right{{70, 300, 340, 40}, SC_SERVO_MID_DEFAULT - PIVOT_RANGE, SC_SERVO_MID_DEFAULT + PIVOT_RANGE, PIVOT_STEP, SC_SERVO_MID_DEFAULT};

};
