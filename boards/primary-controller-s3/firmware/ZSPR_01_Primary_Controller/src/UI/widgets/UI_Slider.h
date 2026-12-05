#pragma once

#include "UI/UI_Color_Schema.h"
#include "zGFX.h"

// A horizontal slider that picks a whole number from min..max in steps of `step`.
//
// Touch anywhere on it and the knob jumps to the finger; drag to move it. The knob only
// stops on min, min+step, min+2*step ... and max (the last step is shorter when the range
// is not a multiple of the step). value() is the knob's position, which is what the
// application reads.
//
// The widget's bounds are its touch area; the knob is as tall as the bounds, so make the
// bounds about 40 px tall for a finger. Moving the knob by touch calls the change
// callback each time the value changes; setValue() moves it without calling back.
class UI_Slider : public zgfx::Widget
{
public:
    using Callback = void (*)(void *user, int32_t value);

    UI_Slider(const zgfx::Rect &r, int32_t minValue, int32_t maxValue, int32_t step, int32_t value)
        : zgfx::Widget(r), _lo(minValue), _hi(maxValue > minValue ? maxValue : minValue),
          _step(step < 1 ? 1 : step), _value(minValue)
    {
        _value = snap(value);
    }

    int32_t value() const { return _value; }
    int32_t minValue() const { return _lo; }
    int32_t maxValue() const { return _hi; }
    int32_t step() const { return _step; }
    bool dragging() const { return _dragging; }

    // Moves the knob (clamped, snapped to the step) without calling the change callback.
    void setValue(int32_t v)
    {
        v = snap(v);
        if (v == _value)
            return;
        _value = v;
        invalidate();
    }

    void setOnChange(Callback cb, void *user)
    {
        _cb = cb;
        _user = user;
    }

    void draw(zgfx::Canvas &c) override
    {
        using namespace zgfx;
        const int r = knobRadius();
        const int cy = _bounds.y + _bounds.h / 2;
        const int x0 = _bounds.x + r;
        const int x1 = _bounds.x + _bounds.w - r;
        const int kx = knobX();

        // Track, then the part up to the knob in the fill colour.
        const int th = 8;
        const Rect track{(int16_t)x0, (int16_t)(cy - th / 2), (int16_t)(x1 - x0), (int16_t)th};
        c.fillRoundRect(track, th / 2, ui_color::SliderTrack);
        c.drawRoundRect(track, th / 2, ui_color::SliderBorder);
        if (kx > x0)
            c.fillRoundRect(Rect{(int16_t)x0, track.y, (int16_t)(kx - x0), (int16_t)th}, th / 2, ui_color::SliderFill);

        // Knob.
        c.fillCircle(kx, cy, r, _dragging ? ui_color::SliderKnobPressed : ui_color::SliderKnob);
        c.drawCircle(kx, cy, r, ui_color::SliderBorder);
    }

    bool onTouch(const zgfx::TouchEvent &e) override
    {
        switch (e.type)
        {
        case zgfx::TouchEvent::Down:
            _dragging = true;
            invalidate();
            moveTo(e.x);
            return true;
        case zgfx::TouchEvent::Move:
            if (_dragging)
                moveTo(e.x);
            return true;
        case zgfx::TouchEvent::Up:
            if (_dragging)
            {
                _dragging = false;
                invalidate();
            }
            return true;
        }
        return false;
    }

private:
    int32_t _lo;
    int32_t _hi;
    int32_t _step;
    int32_t _value;
    bool _dragging = false;
    Callback _cb = nullptr;
    void *_user = nullptr;

    int knobRadius() const { return _bounds.h / 2 - 1; }

    int knobX() const
    {
        const int r = knobRadius();
        const int32_t span = _bounds.w - 2 * r;
        const int32_t range = _hi - _lo;
        return _bounds.x + r + (range > 0 ? (int)(((int64_t)(_value - _lo) * span) / range) : 0);
    }

    // Clamps to min..max and rounds to the nearest step from min.
    int32_t snap(int32_t v) const
    {
        if (v <= _lo)
            return _lo;
        if (v >= _hi)
            return _hi;
        v = _lo + ((v - _lo + _step / 2) / _step) * _step;
        return v > _hi ? _hi : v;
    }

    // Knob to the value under screen x.
    void moveTo(int x)
    {
        const int r = knobRadius();
        const int32_t span = _bounds.w - 2 * r;
        int32_t px = x - (_bounds.x + r);
        if (px < 0)
            px = 0;
        if (px > span)
            px = span;
        const int32_t raw = _lo + (int32_t)(((int64_t)px * (_hi - _lo) + span / 2) / (span > 0 ? span : 1));
        const int32_t v = snap(raw);
        if (v == _value)
            return;
        _value = v;
        invalidate();
        if (_cb)
            _cb(_user, _value);
    }
};
