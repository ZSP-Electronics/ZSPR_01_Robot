#pragma once

#include "UI/UI_Color_Schema.h"
#include "zGFX.h"

// Controller-style input widgets for the manual control screen. Both spring back to zero
// when the finger lifts, like the real parts they copy, and neither calls back: the app
// reads them once a frame.

// An analog stick: a round pad with a knob that follows the finger, limited to the pad.
// x() / y() are -1000..1000, x right and y UP (a pad's "forward"), 0 when released. The
// bounds should be square; the pad is the largest circle that fits.
class UI_Joystick : public zgfx::Widget
{
public:
    explicit UI_Joystick(const zgfx::Rect &r) : zgfx::Widget(r) {}

    int x() const { return _x; }
    int y() const { return _y; }
    bool active() const { return _active; }

    void draw(zgfx::Canvas &c) override
    {
        const int cx = _bounds.x + _bounds.w / 2;
        const int cy = _bounds.y + _bounds.h / 2;
        const int r = radius();
        c.fillCircle(cx, cy, r, ui_color::StickBase);
        c.drawCircle(cx, cy, r, ui_color::StickRing);
        c.drawHLine(cx - r + 4, cy, 2 * r - 8, ui_color::StickRing);
        c.drawVLine(cx, cy - r + 4, 2 * r - 8, ui_color::StickRing);
        const int t = travel();
        const int kx = cx + _x * t / 1000;
        const int ky = cy - _y * t / 1000;
        c.fillCircle(kx, ky, knob(), _active ? ui_color::StickKnobActive : ui_color::StickKnob);
        c.drawCircle(kx, ky, knob(), ui_color::StickRing);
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
    int knob() const { return radius() * 2 / 5; }
    int travel() const { return radius() - knob(); } // knob centre stays this far from the middle

    void set(int x, int y)
    {
        if (x == _x && y == _y)
            return;
        _x = x;
        _y = y;
        invalidate();
    }

    void moveTo(int px, int py)
    {
        const int t = travel();
        long dx = px - (_bounds.x + _bounds.w / 2);
        long dy = (_bounds.y + _bounds.h / 2) - py; // up positive
        const long d2 = dx * dx + dy * dy;
        if (d2 > (long)t * t) // outside the travel circle: project onto it
        {
            const float f = (float)t / sqrtf((float)d2);
            dx = (long)(dx * f);
            dy = (long)(dy * f);
        }
        set((int)(dx * 1000 / t), (int)(dy * 1000 / t));
    }
};

// An analog trigger: a horizontal bar, touch along it sets 0..1000 (left end 0). 0 when released.
class UI_Trigger : public zgfx::Widget
{
public:
    UI_Trigger(const zgfx::Rect &r, const char *label) : zgfx::Widget(r), _label(label) {}

    int value() const { return _value; }

    void draw(zgfx::Canvas &c) override
    {
        using namespace zgfx;
        const int fill = (int)((long)_bounds.w * _value / 1000);
        c.fillRoundRect(_bounds, 6, ui_color::StickBase);
        if (fill > 4)
            c.fillRoundRect(Rect{_bounds.x, _bounds.y, (int16_t)fill, _bounds.h}, 6, ui_color::StickKnobActive);
        c.drawRoundRect(_bounds, 6, ui_color::StickRing);
        const int scale = 2;
        c.drawText(_bounds.x + (_bounds.w - Canvas::textWidth(_label, scale)) / 2,
                   _bounds.y + (_bounds.h - Canvas::textHeight(_label, scale)) / 2, _label, ui_color::TextTitle, scale);
    }

    bool onTouch(const zgfx::TouchEvent &e) override
    {
        switch (e.type)
        {
        case zgfx::TouchEvent::Down:
        case zgfx::TouchEvent::Move:
            set(constrain((int)((long)(e.x - _bounds.x) * 1000 / (_bounds.w > 0 ? _bounds.w : 1)), 0, 1000));
            return true;
        case zgfx::TouchEvent::Up:
            set(0);
            return true;
        }
        return false;
    }

private:
    const char *_label;
    int _value = 0;

    void set(int v)
    {
        if (v == _value)
            return;
        _value = v;
        invalidate();
    }
};
