#include "Controller_App.h"
#include "UI/UI_Color_Schema.h"
#include <stdio.h>

void Controller_App::onStart()
{
    _screen.add(&_title);
    _screen.add(&_mode);
    _screen.add(&_l2);
    _screen.add(&_r2);
    _screen.add(&_l1);
    _screen.add(&_r1);
    _screen.add(&_select);
    _screen.add(&_start);
    _screen.add(&_reverse);
    _screen.add(&_leftStick);
    _screen.add(&_rightStick);

    for (zgfx::Button *b : {&_l1, &_r1, &_select, &_start, &_reverse})
    {
        b->setScale(2);
        ui_color::styleButton(*b);
    }
}

void Controller_App::onEnter()
{
    releaseInputs();
    _shownMode = -1; // show the mode on the first frame
}

// Home: release every control and send the robot back to its default pose.
void Controller_App::onExit()
{
    releaseInputs();
    _procedure.returnToDefault();
}

void Controller_App::releaseInputs()
{
    Master_Controller &in = _procedure.cInput;
    in.but_L1 = in.but_R1 = false;
    in.but_L2 = in.but_R2 = 0;
    in.but_Y = false;
    in.start = in.select = false;
    in.joy_lx = in.joy_ly = in.joy_rx = in.joy_ry = 0;
}

// 64x64 launcher icon: a gamepad.
void Controller_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconArms);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    c.fillRoundRect(Rect{8, 20, 48, 26}, 10, ui_color::IconText);   // body
    c.fillCircle(20, 33, 6, ui_color::IconArms);                    // left stick
    c.fillCircle(44, 36, 4, ui_color::IconAccent);                  // buttons
    c.fillCircle(50, 30, 3, ui_color::IconAccent);
    c.fillRect(Rect{26, 12, 12, 5}, ui_color::IconText);            // shoulder
}

// Every frame while the app is up: the controls are the controller's inputs.
void Controller_App::refresh()
{
    Master_Controller &in = _procedure.cInput;
    in.joy_lx = _leftStick.x();
    in.joy_ly = _leftStick.y();
    in.joy_rx = _rightStick.x();
    in.joy_ry = _rightStick.y();
    in.but_L2 = _l2.value();
    in.but_R2 = _r2.value();
    in.but_L1 = _l1.pressed();
    in.but_R1 = _r1.pressed();
    in.but_Y = _reverse.pressed();
    in.start = _start.pressed();
    in.select = _select.pressed();

    const int mode = (int)_procedure.driveMode();
    if (mode != _shownMode)
    {
        _shownMode = mode;
        char text[zgfx::Label::MAX_TEXT];
        snprintf(text, sizeof(text), "Mode: %s", Robot_Protocol::driveModeName(_procedure.driveMode()));
        _mode.setText(text);
    }
}
