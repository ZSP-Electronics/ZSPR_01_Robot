#include "Controller_App.h"

// Face-button colours, as on the pad.
static void styleFace(zgfx::Button &b, zgfx::color_t face, zgfx::color_t pressed)
{
    b.setColors(ui_color::ButtonText, face, pressed, ui_color::ButtonBorder);
    b.setScale(2);
}

void Controller_App::onStart()
{
    _screen.add(&_l2);
    _screen.add(&_r2);
    _screen.add(&_l1);
    _screen.add(&_r1);
    _screen.add(&_ls);
    _screen.add(&_l3);
    _screen.add(&_dUp);
    _screen.add(&_dLeft);
    _screen.add(&_dRight);
    _screen.add(&_dDown);
    _screen.add(&_y);
    _screen.add(&_x);
    _screen.add(&_b);
    _screen.add(&_a);
    _screen.add(&_select);
    _screen.add(&_start);
    _screen.add(&_rs);
    _screen.add(&_r3);
    _screen.add(&_status);

    for (zgfx::Button *b : {&_l1, &_r1, &_l3, &_r3, &_dUp, &_dLeft, &_dRight, &_dDown, &_select, &_start})
        ui_color::styleButton(*b);
    for (zgfx::Button *b : {&_l1, &_r1, &_dUp, &_dLeft, &_dRight, &_dDown})
        b->setScale(2);
    for (zgfx::Button *b : {&_l3, &_r3, &_select, &_start})
        b->setScale(1);

    using zgfx::rgb;
    styleFace(_a, rgb(30, 120, 60), rgb(60, 180, 90));
    styleFace(_b, rgb(140, 40, 40), rgb(200, 80, 80));
    styleFace(_x, rgb(40, 70, 150), rgb(80, 120, 210));
    styleFace(_y, rgb(150, 120, 20), rgb(210, 180, 50));
}

// The pad starts and ends released: nothing held over from another app, and leaving never
// leaves a stick driving the treads.
void Controller_App::onEnter()
{
    _procedure.manual.releaseAll();
}

void Controller_App::onExit()
{
    _procedure.manual.releaseAll();
}

// 64x64 launcher icon: a game pad.
void Controller_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconController);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    c.fillRoundRect(Rect{8, 20, 48, 26}, 12, ui_color::IconText);          // body
    c.fillRect(Rect{16, 31, 12, 4}, ui_color::IconController);             // d-pad
    c.fillRect(Rect{20, 27, 4, 12}, ui_color::IconController);
    c.fillCircle(42, 28, 3, ui_color::IconAccent);                         // buttons
    c.fillCircle(48, 34, 3, ui_color::IconAccent);
    c.fillCircle(36, 34, 3, ui_color::IconController);                     // stick
}

// Every frame: the widgets become one controller state for the robot.
void Controller_App::refresh()
{
    Master_Controller in{};
    in.dpad_up = _dUp.pressed();
    in.dpad_down = _dDown.pressed();
    in.dpad_left = _dLeft.pressed();
    in.dpad_right = _dRight.pressed();
    in.but_A = _a.pressed();
    in.but_B = _b.pressed();
    in.but_X = _x.pressed();
    in.but_Y = _y.pressed();
    in.start = _start.pressed();
    in.select = _select.pressed();
    in.but_L1 = _l1.pressed();
    in.but_R1 = _r1.pressed();
    in.but_L2 = _l2.value();
    in.but_R2 = _r2.value();
    in.but_L3 = _l3.pressed();
    in.but_R3 = _r3.pressed();
    in.joy_lx = _ls.x();
    in.joy_ly = _ls.y();
    in.joy_rx = _rs.x();
    in.joy_ry = _rs.y();
    _procedure.manual.setInput(in);

    if (_procedure.animationRunning())
        _status.setText("Animation running");
    else if (!_procedure.jointControlAllowed())
        _status.setText("Servos busy");
    else
        _status.setText("Manual control");
}
