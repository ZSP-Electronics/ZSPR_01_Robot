#pragma once

#include "../UI_Base.h"
#include "../widgets/UI_ScrollList.h"

// How many animations the list shows at once; more than this and it scrolls (drag the list).
#define ANIM_LIST_VISIBLE_ROWS 5

// The robot's stored animations (Animation_Interface, the Bottango export in
// ZSPR_Robot_01/animations/) as a list, each with a Run button. A running animation's button
// reads "Stop". Animations play once and hold their last pose; manual control is off while
// one plays and resumes when it ends. An animation keeps playing if the app is left.
class Animations_App : public UI_Base
{
public:
    Animations_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, "Animations", {343, 262}) {}

protected:
    void onStart() override;
    void onEnter() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    static void s_run(void *self, int index);
    static const char *s_name(void *self, int index);
    void run(int index);

    // Layout for the round 480x480 panel (see UITest_App.h). "Animations" at scale 3 is
    // 180 px wide; x = 240 - 180/2. The list is 320 wide, 5 rows of 56 px: its corners are
    // within 220 px of the centre.
    zgfx::Label _title{{150, 44, 180, 24}, "Animations", ui_color::TextTitle, ui_color::Background, 3};
    UI_ScrollList _list{{80, 90, 320, ANIM_LIST_VISIBLE_ROWS * 56}, ANIM_LIST_VISIBLE_ROWS};
    zgfx::Label _status{{110, 378, 260, 16}, "", ui_color::TextLabel, ui_color::Background, 2};
    bool _refused = false; // the last Run was refused
};
