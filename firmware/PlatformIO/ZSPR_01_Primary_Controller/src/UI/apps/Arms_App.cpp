#include "Arms_App.h"
#include "UI/UI_Color_Schema.h"
#include <stdio.h>

void Arms_App::onStart()
{
    _screen.add(&_title);
    _screen.add(&_toggle);
    _screen.add(&_leftLabel);
    _screen.add(&_left);
    _screen.add(&_rightLabel);
    _screen.add(&_right);

    _toggle.setScale(2);
    _toggle.setOnClick(&Arms_App::s_toggled, this);
    ui_color::styleButton(_toggle);

    _left.setOnChange(&Arms_App::s_leftMoved, this);
    _right.setOnChange(&Arms_App::s_rightMoved, this);
}

// The toggle and sliders show what was last set here; nothing is sent on entry.
void Arms_App::onEnter()
{
    setExtended(_extended);
}

// 64x64 launcher icon: two arms reaching out from a body.
void Arms_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconArms);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    c.fillRoundRect(Rect{24, 26, 16, 26}, 4, ui_color::IconText);   // body
    c.fillRect(Rect{8, 28, 16, 6}, ui_color::IconAccent);           // left arm
    c.fillRect(Rect{40, 28, 16, 6}, ui_color::IconAccent);          // right arm
    c.fillCircle(32, 16, 6, ui_color::IconText);                    // head
}

void Arms_App::setExtended(bool on)
{
    _extended = on;
    // Generic controller input: controlArms() extends on R1 / L1 and retracts on release.
    _procedure.cInput.but_R1 = on;
    _procedure.cInput.but_L1 = on;
    // The label is the action the next click performs; the arms start retracted, so it
    // reads "Extend Arms" first. The button is highlighted while the arms are extended.
    _toggle.setLabel(on ? "Retract Arms" : "Extend Arms");
    if (on)
        ui_color::styleButtonSelected(_toggle);
    else
        ui_color::styleButton(_toggle);
}

void Arms_App::s_toggled(void *self)
{
    Arms_App *a = static_cast<Arms_App *>(self);
    a->setExtended(!a->_extended);
}

// The knob's value is the pivot position (calibrated units).
void Arms_App::s_leftMoved(void *self, int32_t value)
{
    Arms_App *a = static_cast<Arms_App *>(self);
    a->_procedure.setJointTarget(SLOT_FL, (int16_t)value, WAIST_PIVOT_SPEED);
}

void Arms_App::s_rightMoved(void *self, int32_t value)
{
    Arms_App *a = static_cast<Arms_App *>(self);
    a->_procedure.setJointTarget(SLOT_FR, (int16_t)value, WAIST_PIVOT_SPEED);
}

void Arms_App::refresh()
{
    char text[zgfx::Label::MAX_TEXT];
    snprintf(text, sizeof(text), "Left pivot  %ld", (long)_left.value());
    _leftLabel.setText(text);
    snprintf(text, sizeof(text), "Right pivot  %ld", (long)_right.value());
    _rightLabel.setText(text);
}
