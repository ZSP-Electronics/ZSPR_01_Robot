#pragma once

#include "../UI_Base.h"

// Bottango mode switch. Bottango and the CLI share one serial port, so only one owns it:
// the button hands the port to Bottango (CLI off) and back.
class Bottango_App : public UI_Base
{
public:
    Bottango_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, "Bottango", {73, 262}) {}

protected:
    void onStart() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    void toggleBottango();
    static void s_clicked(void *self);

    // Layout for the round 480x480 panel (see UITest_App.h): every corner is within
    // 230 px of the centre. Home button at y 416..456.
    // "Bottango" at scale 3 is 144 px wide; x = 240 - 144/2.
    zgfx::Label _title{{168, 48, 150, 24}, "Bottango", ui_color::TextTitle, ui_color::Background, 3};
    zgfx::Label _modeLabel{{70, 170, 340, 16}, "Mode: CLI", ui_color::TextLabel, ui_color::Background, 2};
    zgfx::Button _bottangoBtn{{95, 210, 290, 60}, "Bottango"};
};
