#include "UITest_App.h"
#include "UI/UI_Color_Schema.h"
#include <stdio.h>
#include <math.h>

void UITest_App::onStart()
{
    // Draw order is add order: later widgets are on top, and get touches first.
    _screen.add(&_title);
    _screen.add(&_labelCaption);
    _screen.add(&_labelValue);
    _screen.add(&_bar);
    _screen.add(&_horizon);
    _screen.add(&_compass);
    _screen.add(&_imuValue);
    _screen.add(&_button);
    _screen.add(&_toggle);

    // Created here, in the UI task, like the other apps' dynamic widgets.
    _iconBtn = new UI_IconButton(zgfx::Point{104, 316}, icon(), "Icon", &UITest_App::s_tapped, this);
    _screen.add(_iconBtn);
    _screen.add(&_drop); // last: its open grid covers what is below

    _button.setOnClick(&UITest_App::s_tapped, this);
    _toggle.setOnClick(&UITest_App::s_toggled, this);
    ui_color::styleButton(_button);
    ui_color::styleButton(_toggle);
    _bar.setColors(ui_color::BarFill, ui_color::BarBackground, ui_color::BarBorder);
}

// 64x64 launcher icon: a row of test swatches.
void UITest_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconUITest);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    c.fillRect(Rect{12, 14, 40, 8}, colors::Green);
    c.fillRect(Rect{12, 28, 40, 8}, colors::Yellow);
    c.fillRect(Rect{12, 42, 40, 8}, colors::Red);
}

void UITest_App::s_tapped(void *self)
{
    static_cast<UITest_App *>(self)->_taps++;
}

void UITest_App::s_toggled(void *self)
{
    UITest_App *a = static_cast<UITest_App *>(self);
    a->_toggled = !a->_toggled;
    a->_toggle.setLabel(a->_toggled ? "Toggle: On" : "Toggle: Off");
}

// Orientation and heading: roll/pitch from the accelerometer, heading tilt-compensated.
void UITest_App::refreshImu()
{
    char text[zgfx::Label::MAX_TEXT];
    bool attOk = false, hdgOk = false;
    float pitch = 0, roll = 0, hdg = 0;

    IMU_Module *imu = _robot.imu();
    if (imu)
    {
        // One lock around the reads: a single wait for the IMU task, all values
        // from the same update(). The IMU accessors return cached values and don't
        // touch the I2C bus, so this never waits on other I2C users.
        Universal_Module::DataLock lock(*imu);
        attOk = imu->is_accel_ok();
        if (attOk)
        {
            pitch = UI_PITCH_SIGN * imu->get_pitch();
            roll = UI_ROLL_SIGN * imu->get_roll();
        }
        hdgOk = imu->is_heading_ok();
        if (hdgOk)
            hdg = imu->get_heading() + UI_HEADING_OFFSET_DEG;
    }

    // Light low-pass so sensor noise doesn't make the dials shimmer (and repaint
    // every frame); the first sample, or one after a dropout, is taken as is.
    if (attOk)
    {
        _fPitch = _fAttSeen ? _fPitch + UI_IMU_SMOOTHING * (pitch - _fPitch) : pitch;
        _fRoll = _fAttSeen ? _fRoll + UI_IMU_SMOOTHING * (roll - _fRoll) : roll;
        _fAttSeen = true;
    }
    else
    {
        _fAttSeen = false;
    }
    if (hdgOk)
    {
        if (_fHdgSeen)
        {
            float d = fmodf(hdg - _fHdg, 360.0f); // shortest way round the circle
            if (d > 180.0f)
                d -= 360.0f;
            else if (d < -180.0f)
                d += 360.0f;
            _fHdg += UI_IMU_SMOOTHING * d;
        }
        else
        {
            _fHdg = hdg;
        }
        _fHdgSeen = true;
    }
    else
    {
        _fHdgSeen = false;
    }

    _horizon.setValid(attOk);
    _compass.setValid(hdgOk);
    if (attOk)
        _horizon.setAttitude(_fPitch, _fRoll);
    if (hdgOk)
        _compass.setHeading(_fHdg);

    // Text readout from the dials' own (stepped) values, so it only repaints
    // when a dial does.
    if (attOk && hdgOk)
        snprintf(text, sizeof(text), "H%03ld P%+03ld R%+03ld", lroundf(_compass.heading()),
                 lroundf(_horizon.pitch()), lroundf(_horizon.roll()));
    else
        snprintf(text, sizeof(text), "IMU ---");
    _imuValue.setText(text);
}

// Setters only mark an area dirty when the value actually changed, so calling this
// every frame costs almost nothing and redraws only what moved.
void UITest_App::refresh()
{
    char text[zgfx::Label::MAX_TEXT];

    // The bar sweeps 0..100 about every ten seconds.
    _bar.setValue((int32_t)((millis() / 100) % 101));

    snprintf(text, sizeof(text), "Taps %d  Pick %d", _taps, _drop.value());
    _labelValue.setText(text);

    refreshImu();
}
