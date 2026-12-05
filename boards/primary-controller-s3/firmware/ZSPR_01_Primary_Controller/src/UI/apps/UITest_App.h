#pragma once

#include "../UI_Base.h"
#include "../widgets/UI_Dropdown.h"
#include "../widgets/UI_IconButton.h"

// IMU axis conventions. The roll/pitch signs depend on how the board is mounted;
// if the horizon tilts the wrong way, flip the matching sign to -1. Heading is
// offset by UI_HEADING_OFFSET_DEG (add the mounting angle between the board's
// forward axis and the robot's).
// Mounting rotation (board upright vs flat) is IMU_MOUNT_ROTATE_DEG in IMU_Module.h.
// Dial smoothing: 0..1, fraction of the gap closed per frame. Higher follows
// faster but is noisier; 1 disables smoothing.
#define UI_IMU_SMOOTHING 0.5f
#define UI_ROLL_SIGN 1
#define UI_PITCH_SIGN 1
#define UI_HEADING_OFFSET_DEG 0.0f

// "UI Test": one of every widget the UI has, for checking looks and touch.
//   Label, Button, ProgressBar (sweeps on its own), Horizon and Compass (live IMU),
//   UI_IconButton and UI_Dropdown. The notification panel and overlay are not here:
//   they open by swiping on the home screen.
class UITest_App : public UI_Base
{
public:
    UITest_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, "UI Test", {73, 150}) {}

protected:
    void onStart() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    // Smoothed IMU values shown on the dials.
    float _fPitch = 0, _fRoll = 0, _fHdg = 0;
    bool _fAttSeen = false, _fHdgSeen = false;
    int _taps = 0;
    bool _toggled = false;

    void refreshImu(); // dials and readout from the IMU
    static void s_tapped(void *self);
    static void s_toggled(void *self);

    // 480x480 round panel: only the circle of radius 240 around (240,240) is
    // visible. Layout keeps every widget corner inside a 230 px radius (10 px
    // margin). Text is the 5x7 font at an integer scale: scale 2 is a 12x16 cell,
    // scale 3 is 18x24. The Home button occupies y 416..456 at the bottom.

    // "UI Test" at scale 3 is 126 px wide; x = 240 - 126/2.
    zgfx::Label _title{{177, 44, 126, 24}, "UI Test", ui_color::TextTitle, ui_color::Background, 3};

    // Label: a caption and a value.
    zgfx::Label _labelCaption{{70, 84, 130, 16}, "Label", ui_color::TextLabel, ui_color::Background, 2};
    zgfx::Label _labelValue{{200, 84, 210, 16}, "Taps 0  Pick 1", ui_color::TextHighlight, ui_color::Background, 2};

    // ProgressBar.
    zgfx::ProgressBar _bar{{70, 108, 340, 18}, 0, 100};

    // Horizon and Compass, 96 px each, centres 75 px either side of the vertical axis.
    zgfx::Horizon _horizon{{117, 138, 96, 96}};
    zgfx::Compass _compass{{267, 138, 96, 96}};
    zgfx::Label _imuValue{{70, 238, 340, 16}, "---", ui_color::TextValue, ui_color::Background, 2};

    // Buttons.
    zgfx::Button _button{{90, 262, 140, 36}, "Button"};
    zgfx::Button _toggle{{250, 262, 140, 36}, "Toggle: Off"};

    // Icon button (this app's own icon) and drop-down. Created in onStart(), the icon
    // needs drawing first. The drop-down is added last so its open grid draws on top.
    UI_IconButton *_iconBtn = nullptr;
    UI_Dropdown _drop{{200, 320, 190, 36}, "Pick: ", 1, 4, 4, 36};
};
