#pragma once

#include <stdio.h>
#include "UI/UI_Color_Schema.h"
#include "../UI_Base.h"
#include "Robot_Protocol.h"

// A status panel that drops over whatever else is on a screen: battery level, system and
// motor rail voltage/current, the battery link and the serial-port mode.
//
// Closed, it is invisible and takes no touches. Open, it draws one panel and swallows
// touches; tapping outside the panel closes it. Like UI_Overlay it does not detect the
// gesture that opens it: the owning screen calls open()/close()/toggle(), typically from
// UI_Base::onSwipe(), and calls refresh() every frame.
//
// refresh() reads the live values only while open, and repaints just the panel, and only
// when a displayed value actually changed.
//
// attach() adds it to a zgfx::Screen. Add it after the widgets it covers.
class UI_Notifications : public zgfx::Widget
{
public:
    // area: the whole screen (so a tap outside the panel can be caught).
    // panel: the visible rounded panel the readouts sit in.
    UI_Notifications(const zgfx::Rect &area, const zgfx::Rect &panel, HAL_Robot_Module &robot, Robot_Protocol &procedure)
        : zgfx::Widget(area), _panel(panel), _robot(robot), _procedure(procedure)
    {
        setVisible(false); // not on a screen yet, so this only clears the flag
    }

    void attach(zgfx::Screen &screen) { screen.add(this); }

    bool isOpen() const { return _open; }
    void open() { setOpen(true); }
    void close() { setOpen(false); }
    void toggle() { setOpen(!_open); }

    // The Calibrate button: the owner opens the calibration app (the pop-ups live there).
    using Callback = void (*)(void *user);
    void setOnCalibrate(Callback cb, void *user)
    {
        _onCalibrate = cb;
        _onCalibrateUser = user;
    }

    // Every frame, before rendering.
    void refresh()
    {
        if (!_open)
            return;
        Snap s = read();
        if (!same(s, _snap))
        {
            _snap = s;
            invalidate(_panel);
        }
    }

    void draw(zgfx::Canvas &c) override
    {
        using namespace zgfx;
        const int scale = 2;
        c.fillRoundRect(_panel, 18, ui_color::PanelFace);
        c.drawRoundRect(_panel, 18, colors::LightGray);

        const int left = _panel.x + 14;
        const int right = _panel.x + _panel.w - 14;
        char text[32];

        c.drawText(_panel.x + (_panel.w - Canvas::textWidth("Status", scale)) / 2, _panel.y + 12, "Status", colors::LightGray, scale);

        // Battery: voltage and percentage, then a bar.
        color_t battColor = colors::White;
        int pct = 0;
        if (_snap.battOk)
        {
            pct = percent(_snap.battMv);
            battColor = pct > 30 ? colors::Green : (pct > 15 ? colors::Yellow : colors::Red);
            snprintf(text, sizeof(text), "%lu.%02lu V  %d%%", (unsigned long)(_snap.battMv / 1000),
                     (unsigned long)((_snap.battMv % 1000) / 10), pct);
        }
        else
        {
            snprintf(text, sizeof(text), "---");
        }
        row(c, left, right, _panel.y + 44, "Battery", text, battColor);

        const Rect bar{(int16_t)left, (int16_t)(_panel.y + 66), (int16_t)(right - left), 14};
        c.fillRect(bar, colors::Black);
        c.drawRect(bar, colors::LightGray);
        const int fill = (bar.w - 2) * pct / 100;
        if (fill > 0)
            c.fillRect(Rect{(int16_t)(bar.x + 1), (int16_t)(bar.y + 1), (int16_t)fill, (int16_t)(bar.h - 2)}, battColor);

        // Rails.
        rail(c, left, right, _panel.y + 96, "System", _snap.sysOk, _snap.sysMv, _snap.sysMa);
        rail(c, left, right, _panel.y + 122, "Motor", _snap.motOk, _snap.motMv, _snap.motMa);

        row(c, left, right, _panel.y + 148, "Link", _snap.link ? "OK" : "No link", _snap.link ? colors::Green : colors::Red);
        row(c, left, right, _panel.y + 174, "Mode", _snap.bottango ? "Bottango" : "CLI", colors::White);
        row(c, left, right, _panel.y + 200, "Drive", Robot_Protocol::driveModeName((Robot_Protocol::DriveMode)_snap.drive), colors::White);

        drawButton(c, calibrateRect(), "Calibrate", _snap.canCal);
    }

    bool onTouch(const zgfx::TouchEvent &e) override
    {
        switch (e.type)
        {
        case zgfx::TouchEvent::Down:
            _downHit = hit(e.x, e.y);
            _downOutside = !_panel.contains(e.x, e.y);
            return true;
        case zgfx::TouchEvent::Move:
            return true;
        case zgfx::TouchEvent::Up:
        {
            const Hit h = hit(e.x, e.y);
            if (h != Hit::None && h == _downHit)
                activate(h);
            else if (_downOutside && !_panel.contains(e.x, e.y))
                close();
            _downHit = Hit::None;
            _downOutside = false;
            return true;
        }
        }
        return false;
    }

private:
    enum class Hit : uint8_t { None, Calibrate };

    Hit _downHit = Hit::None;
    Callback _onCalibrate = nullptr;
    void *_onCalibrateUser = nullptr;

    zgfx::Rect calibrateRect() const
    {
        return zgfx::Rect{(int16_t)(_panel.x + 70), (int16_t)(_panel.y + 232), 200, 34};
    }

    Hit hit(int x, int y) const
    {
        return (_snap.canCal && calibrateRect().contains(x, y)) ? Hit::Calibrate : Hit::None;
    }

    void activate(Hit h)
    {
        if (h == Hit::Calibrate && _onCalibrate)
            _onCalibrate(_onCalibrateUser);
    }

    static void drawButton(zgfx::Canvas &c, const zgfx::Rect &r, const char *label, bool enabled)
    {
        using namespace zgfx;
        c.fillRoundRect(r, 8, enabled ? ui_color::ButtonFace : colors::DarkGray);
        c.drawRoundRect(r, 8, enabled ? colors::LightGray : colors::Gray);
        const int scale = 2;
        c.drawText(r.x + (r.w - Canvas::textWidth(label, scale)) / 2, r.y + (r.h - 14) / 2, label,
                   enabled ? colors::White : colors::Gray, scale);
    }

    // Everything draw() shows, so refresh() can tell whether anything changed.
    struct Snap
    {
        bool valid = false;
        bool battOk = false;
        uint32_t battMv = 0;
        bool link = false;
        bool sysOk = false, motOk = false;
        int32_t sysMv = 0, sysMa = 0, motMv = 0, motMa = 0;
        bool bottango = false;
        bool canCal = false; // servo module up and Bottango not holding the bus
        uint8_t drive = 0;   // Robot_Protocol::DriveMode (what the controller's sticks mean)
    };

    zgfx::Rect _panel;
    HAL_Robot_Module &_robot;
    Robot_Protocol &_procedure;
    Snap _snap;
    bool _open = false;
    bool _downOutside = false;

    void setOpen(bool open)
    {
        if (open == _open)
            return;
        _open = open;
        _snap = Snap(); // force the first refresh to repaint with live values
        setVisible(open);
    }

    static bool same(const Snap &a, const Snap &b)
    {
        return a.valid == b.valid && a.battOk == b.battOk && a.battMv == b.battMv && a.link == b.link &&
               a.sysOk == b.sysOk && a.motOk == b.motOk && a.sysMv == b.sysMv && a.sysMa == b.sysMa &&
               a.motMv == b.motMv && a.motMa == b.motMa && a.bottango == b.bottango && a.canCal == b.canCal && a.drive == b.drive;
    }

    static int percent(uint32_t mv)
    {
        if (mv <= UI_BATT_MIN_MV)
            return 0;
        if (mv >= UI_BATT_MAX_MV)
            return 100;
        return (int)((mv - UI_BATT_MIN_MV) * 100 / (UI_BATT_MAX_MV - UI_BATT_MIN_MV));
    }

    Snap read()
    {
        Snap s;
        s.valid = true;

        // Battery and current come from the same peripherals as before.
        Battery_Module *battery = _robot.battery();
        if (battery)
        {
            if (battery->has_battery_voltage() && battery->get_battery_voltage_mV() > 0)
            {
                s.battOk = true;
                s.battMv = battery->get_battery_voltage_mV();
            }
            s.link = battery->is_link_up();
        }

        Current_Module *current = _robot.current();
        if (current)
        {
            // The readings are only valid once the sensors are up.
            const bool up = current->enabled() && current->initialized();
            s.sysOk = up;
            s.sysMv = current->get_sys_voltage_mV();
            s.sysMa = current->get_sys_current_mA();
            s.motOk = up;
            s.motMv = current->get_motor_voltage_mV();
            s.motMa = current->get_motor_current_mA();
        }

        s.bottango = _robot.mode() == ControlMode::Bottango;
        s.canCal = _procedure.calibrationAvailable();
        s.drive = (uint8_t)_procedure.driveMode();
        return s;
    }

    // Label on the left, value flush right.
    static void row(zgfx::Canvas &c, int left, int right, int y, const char *label, const char *value, zgfx::color_t color)
    {
        const int scale = 2;
        c.drawText(left, y, label, zgfx::colors::LightGray, scale);
        c.drawText(right - zgfx::Canvas::textWidth(value, scale), y, value, color, scale);
    }

    static void rail(zgfx::Canvas &c, int left, int right, int y, const char *label, bool ok, int32_t mv, int32_t ma)
    {
        char text[32];
        if (ok)
            snprintf(text, sizeof(text), "%ld.%02ld V %ld mA", (long)(mv / 1000), (long)((mv % 1000) / 10), (long)ma);
        else
            snprintf(text, sizeof(text), "---");
        row(c, left, right, y, label, text, zgfx::colors::White);
    }
};
