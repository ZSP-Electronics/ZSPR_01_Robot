#pragma once

#include "../UI_Base.h"

// Servo calibration. Opened from the Calibrate button in the status panel (swipe down on the
// face), or from the launcher.
//
//              [  Ears  ]
//      [Left Arm]      [Right Arm]
//              [ Clear  ]
//           [Calibrate All]
//
// Each calibrate button runs the calibration process for its group of servos (see
// Robot_Protocol::CalGroup): a warning to keep clear, a countdown, the servos moving slowly to
// the reference pose and releasing, then "set the pose, press Confirm" and the offsets are
// read and stored. Cancel works until the servos have moved. Clear asks for confirmation, then
// resets every calibration value to 0 and erases the stored copy.
//
// The pop-ups are drawn over the buttons by one full-screen widget that swallows touches while
// it is up. Robot_Protocol runs the process from the robot task; this only asks and shows.
// Leaving the app (Home) mid-run calls it off: torque goes back on and nothing is stored.
class Calibration_App : public UI_Base
{
public:
    static constexpr const char *APP_NAME = "Calibrate";

    Calibration_App(HAL_Robot_Module &robot, Robot_Protocol &procedure) : UI_Base(robot, procedure, APP_NAME, {253, 262}) {}

protected:
    void onStart() override;
    void onEnter() override;
    void onExit() override;
    void refresh() override;
    void drawIcon(zgfx::Canvas &c) override;

private:
    using CalGroup = Robot_Protocol::CalGroup;
    using CalState = Robot_Protocol::CalState;

    // The pop-up: a title line, two more lines, and a Confirm and / or a Cancel button.
    // Touches are swallowed anywhere on the screen while it is open, so only its buttons
    // respond.
    class Dialog : public zgfx::Widget
    {
    public:
        using Callback = void (*)(void *user);

        Dialog();
        void setCallbacks(Callback onConfirm, Callback onCancel, void *user);
        // Opens the pop-up (or updates it); redraws only if something changed. confirmLabel
        // null: no Confirm button. line2 / line3 may be "".
        void show(const char *line1, zgfx::color_t color1, const char *line2, const char *line3, const char *confirmLabel, bool cancel);
        void hide();
        bool isOpen() const { return _open; }

        void draw(zgfx::Canvas &c) override;
        bool onTouch(const zgfx::TouchEvent &e) override;

    private:
        enum class Hit : uint8_t { None, Confirm, Cancel };
        static constexpr size_t LINE = 32;
        bool _open = false;
        char _line1[LINE] = "", _line2[LINE] = "", _line3[LINE] = "", _confirm[16] = "";
        zgfx::color_t _color1 = zgfx::colors::White;
        bool _hasConfirm = false;
        bool _hasCancel = false;
        Hit _down = Hit::None;
        Callback _onConfirm = nullptr, _onCancel = nullptr;
        void *_user = nullptr;

        zgfx::Rect box() const;
        zgfx::Rect confirmRect() const;
        zgfx::Rect cancelRect() const;
        Hit hit(int x, int y) const;
    };

    enum class Mode : uint8_t
    {
        None,         // buttons shown
        ConfirmClear, // "Clear calibration?" pop-up
        Running,      // a calibration is under way; the pop-up follows its state
    };
    Mode _mode = Mode::None;
    CalGroup _group = CalGroup::All;
    int _shownSecs = -1; // countdown number last shown

    void startRun(CalGroup group);
    void askClear();
    void confirm();
    void cancel();
    void followRun();
    void updateButtons();
    void setMessage(const char *text, zgfx::color_t color);
    int countdownSecs() const { return (int)((_procedure.calibrationCountdownMs() + 999) / 1000); }

    static void s_earsClicked(void *self) { static_cast<Calibration_App *>(self)->startRun(CalGroup::Ears); }
    static void s_leftClicked(void *self) { static_cast<Calibration_App *>(self)->startRun(CalGroup::LeftArm); }
    static void s_rightClicked(void *self) { static_cast<Calibration_App *>(self)->startRun(CalGroup::RightArm); }
    static void s_allClicked(void *self) { static_cast<Calibration_App *>(self)->startRun(CalGroup::All); }
    static void s_clearClicked(void *self) { static_cast<Calibration_App *>(self)->askClear(); }
    static void s_confirm(void *self) { static_cast<Calibration_App *>(self)->confirm(); }
    static void s_cancel(void *self) { static_cast<Calibration_App *>(self)->cancel(); }

    // Layout for the round 480x480 panel (see UITest_App.h): every corner within ~230 px of
    // the centre; Home button at y 416..456. Text is the 5x7 font: scale 2 = 12x16, 3 = 18x24.
    // "Calibration" at scale 3 is 198 px wide; x = 240 - 198/2.
    zgfx::Label _title{{141, 40, 198, 24}, "Calibration", ui_color::TextTitle, ui_color::Background, 3};
    zgfx::Button _ears{{170, 84, 140, 56}, "Ears"};              // north
    zgfx::Button _left{{52, 150, 140, 56}, "Left Arm"};          // north-west
    zgfx::Button _right{{288, 150, 140, 56}, "Right Arm"};       // north-east
    zgfx::Button _clear{{165, 226, 150, 56}, "Clear"};           // middle
    zgfx::Label _status{{90, 296, 300, 16}, "", ui_color::TextLabel, ui_color::Background, 2};
    zgfx::Button _all{{140, 330, 200, 56}, "Calibrate All"};     // south
    Dialog _dialog;
};
