#pragma once

#include <math.h>
#include "UI/UI_Color_Schema.h"
#include "zGFX.h"

// On-screen versions of a gamepad's analog controls, for the Controller app.

// A thumb stick: touch inside it and the knob follows the finger (held inside the circle); let
// go and it springs back to the centre. x() and y() are -1000..1000, y positive UP (away from
// the player), like the master controller's joy_* fields. Several can be used at once (each
// finger is tracked by the screen).
class UI_Joystick : public zgfx::Widget
{
public:
    explicit UI_Joystick(const zgfx::Rect &r) : zgfx::Widget(r) {}

    int x() const { return _x; }
    int y() const { return _y; }
    bool active() const { return _active; }

    void draw(zgfx::Canvas &c) override
    {
        using namespace zgfx;
        const int cx = _bounds.x + _bounds.w / 2;
        const int cy = _bounds.y + _bounds.h / 2;
        const int r = radius();
        const int kr = knobRadius();
        c.fillCircle(cx, cy, r, ui_color::SliderTrack);
        c.drawCircle(cx, cy, r, ui_color::SliderBorder);
        c.drawHLine(cx - r + 6, cy, 2 * r - 12, ui_color::SliderBorder);
        c.drawVLine(cx, cy - r + 6, 2 * r - 12, ui_color::SliderBorder);
        const int travel = r - kr;
        const int kx = cx + _x * travel / 1000;
        const int ky = cy - _y * travel / 1000;
        c.fillCircle(kx, ky, kr, _active ? ui_color::SliderKnobPressed : ui_color::SliderKnob);
        c.drawCircle(kx, ky, kr, ui_color::SliderBorder);
    }

    bool onTouch(const zgfx::TouchEvent &e) override
    {
        switch (e.type)
        {
        case zgfx::TouchEvent::Down:
            _active = true;
            moveTo(e.x, e.y);
            return true;
        case zgfx::TouchEvent::Move:
            if (_active)
                moveTo(e.x, e.y);
            return true;
        case zgfx::TouchEvent::Up:
            _active = false;
            set(0, 0);
            return true;
        }
        return false;
    }

private:
    int _x = 0, _y = 0;
    bool _active = false;

    int radius() const { return (_bounds.w < _bounds.h ? _bounds.w : _bounds.h) / 2 - 1; }
    int knobRadius() const { return radius() / 3; }

    void set(int x, int y)
    {
        if (x == _x && y == _y)
        {
            invalidate(); // the touch state changed (knob colour)
            return;
        }
        _x = x;
        _y = y;
        invalidate();
    }

    void moveTo(int px, int py)
    {
        const int travel = radius() - knobRadius();
        float dx = (float)(px - (_bounds.x + _bounds.w / 2));
        float dy = (float)((_bounds.y + _bounds.h / 2) - py); // up positive
        const float mag = sqrtf(dx * dx + dy * dy);
        if (mag > (float)travel && mag > 0.0f)
        {
            dx = dx * travel / mag;
            dy = dy * travel / mag;
        }
        set((int)lroundf(dx * 1000.0f / travel), (int)lroundf(dy * 1000.0f / travel));
    }
};

// A trigger: touch along the bar and its value follows the finger from the left edge (0) to the
// right edge (1000); let go and it springs back to 0. Like a gamepad's analog L2 / R2.
class UI_Trigger : public zgfx::Widget
{
public:
    UI_Trigger(const zgfx::Rect &r, const char *label) : zgfx::Widget(r), _label(label) {}

    int value() const { return _value; }

    void draw(zgfx::Canvas &c) override
    {
        using namespace zgfx;
        c.fillRoundRect(_bounds, 8, ui_color::SliderTrack);
        const int fill = (_bounds.w - 4) * _value / 1000;
        if (fill > 8)
            c.fillRoundRect(Rect{(int16_t)(_bounds.x + 2), (int16_t)(_bounds.y + 2), (int16_t)fill, (int16_t)(_bounds.h - 4)}, 6,
                            _active ? ui_color::ButtonSelectedFacePressed : ui_color::ButtonSelectedFace);
        c.drawRoundRect(_bounds, 8, ui_color::SliderBorder);
        const int scale = 2;
        c.drawText(_bounds.x + (_bounds.w - Canvas::textWidth(_label, scale)) / 2,
                   _bounds.y + (_bounds.h - Canvas::textHeight(_label, scale)) / 2, _label, ui_color::ButtonText, scale);
    }

    bool onTouch(const zgfx::TouchEvent &e) override
    {
        switch (e.type)
        {
        case zgfx::TouchEvent::Down:
            _active = true;
            moveTo(e.x);
            return true;
        case zgfx::TouchEvent::Move:
            if (_active)
                moveTo(e.x);
            return true;
        case zgfx::TouchEvent::Up:
            _active = false;
            _value = 0;
            invalidate();
            return true;
        }
        return false;
    }

private:
    const char *_label;
    int _value = 0;
    bool _active = false;

    void moveTo(int px)
    {
        int v = (px - _bounds.x) * 1000 / (_bounds.w > 0 ? _bounds.w : 1);
        v = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        _value = v;
        invalidate();
    }
};
