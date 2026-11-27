#include <Arduino.h> // before the logo: it uses PROGMEM
#include "UI/UI_Color_Schema.h"
#include "UI_Boot.h"
#include "assets/zsp-electronics-logo.h"

// Pop-up geometry. The panel sits as high as the round display allows: its top corners
// are PANEL_MARGIN px inside the circle, so the logo stays visible below it.
static const int PANEL_W = 360;
static const int PANEL_MARGIN = 6;
static const int HEADER_H = 25;
static const int FOOTER_H = 52;

UI_Boot::View::View(UI_Boot &owner) : zgfx::Widget(zgfx::Rect{0, 0, BOARD_TFT_WIDTH, BOARD_TFT_HEIGHT}), _o(owner) {}

zgfx::Rect UI_Boot::View::panel() const
{
    const int h = HEADER_H + _o._count * rowH() + FOOTER_H;
    // The y at which the circle (radius 240 minus the margin) is as wide as the panel.
    const float r = BOARD_TFT_WIDTH / 2.0f - PANEL_MARGIN;
    const float half = PANEL_W / 2.0f;
    const int top = (int)ceilf(BOARD_TFT_HEIGHT / 2.0f - sqrtf(r * r - half * half));
    return zgfx::Rect{(int16_t)((BOARD_TFT_WIDTH - PANEL_W) / 2), (int16_t)top, PANEL_W, (int16_t)h};
}

// Rows shrink when many modules are enabled so the panel still fits.
int UI_Boot::View::rowH() const
{
    return _o._count > 10 ? 16 : 20;
}

void UI_Boot::View::draw(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.blitPixels(zsp_electronics_logo, ZSP_ELECTRONICS_LOGO_WIDTH, ZSP_ELECTRONICS_LOGO_HEIGHT, Point{0, 0});
    if (_o._phase == Phase::Logo)
        return;

    const Rect p = panel();
    c.fillRoundRect(p, 16, ui_color::BootPanelFace);
    c.drawRoundRect(p, 16, colors::LightGray);

    const int scale = 2;
    const int left = p.x + 16;
    const int right = p.x + p.w - 16;
    c.drawText(p.x + (p.w - Canvas::textWidth("Booting", scale)) / 2, p.y + 12, "Booting", colors::White, scale);

    for (uint8_t i = 0; i <= _o._cur && i < _o._count; i++)
    {
        const int y = p.y + HEADER_H + i * rowH();
        c.drawText(left, y, _o._items[i].name, colors::LightGray, scale);

        const char *status;
        color_t color;
        if (i >= _o._resolved)
        {
            status = "Initializing";
            color = colors::Yellow;
        }
        else if (_o._items[i].ok)
        {
            status = _o._items[i].stored ? "Loaded" : "OK";
            color = colors::Green;
        }
        else if (_o._items[i].stored)
        {
            status = "Default"; // nothing stored yet: not a fault
            color = colors::Yellow;
        }
        else
        {
            status = "FAIL";
            color = colors::Red;
        }
        c.drawText(right - Canvas::textWidth(status, scale), y, status, color, scale);
    }

    if (_o._phase == Phase::Done)
    {
        const int y = p.y + HEADER_H + _o._count * rowH() + 8;
        const char *l1 = "Booting complete.";
        const char *l2 = "Running main program";
        c.drawText(p.x + (p.w - Canvas::textWidth(l1, scale)) / 2, y, l1, colors::White, scale);
        c.drawText(p.x + (p.w - Canvas::textWidth(l2, scale)) / 2, y + 20, l2, colors::White, scale);
    }
}

void UI_Boot::onStart()
{
    _screen.add(&_view);
}

// The module list is read when the screen opens, after all module setup() calls.
void UI_Boot::onEnter()
{
    collect();
    restart();
}

void UI_Boot::addItem(const char *name, const Universal_Module *module)
{
    if (!module || !module->enabled() || _count >= MAX_ITEMS)
        return;
    _items[_count++] = {name, module->initialized(), false};
}

void UI_Boot::addStored(const char *name, bool loaded)
{
    if (_count < MAX_ITEMS)
        _items[_count++] = {name, loaded, true};
}

void UI_Boot::collect()
{
    _count = 0;
    addItem("Display", _robot.display);
    addItem("Servos", _robot.servo);
    addItem("CLI", _robot.cli);
    addItem("Bottango", _robot.bottango);
    addItem("Current", _robot.peripheral(Peripheral::Current));
    addItem("IMU", _robot.peripheral(Peripheral::IMU));
    addItem("Battery", _robot.peripheral(Peripheral::Battery));
    addItem("ToF", _robot.peripheral(Peripheral::TOF));
    addItem("SD card", _robot.peripheral(Peripheral::SDCard));
    addItem("Cap touch", _robot.peripheral(Peripheral::CapTouch));

    // What was found in NVS (calibration: Servo_Module, limits: Robot_Protocol).
    addStored("Calibration", _procedure.calibration_loaded);
    addStored("Min limits", _procedure.minimum_loaded);
    addStored("Max limits", _procedure.maximum_loaded);
}

void UI_Boot::restart()
{
    _phase = Phase::Logo;
    _t0 = millis();
    _cur = 0;
    _resolved = 0;
    _view.invalidate();
}

void UI_Boot::refresh()
{
    const uint32_t now = millis();
    const uint32_t elapsed = now - _t0;

    switch (_phase)
    {
    case Phase::Logo:
        if (elapsed >= UI_BOOT_LOGO_MS)
        {
            _phase = _count ? Phase::Modules : Phase::Done;
            _t0 = now;
            _view.invalidate();
        }
        break;

    case Phase::Modules:
        if (elapsed >= UI_BOOT_INIT_MS)
        {
            _resolved = _cur + 1; // this module shows its result
            if (_cur + 1 < _count)
            {
                _cur++; // the next one starts initializing
            }
            else
            {
                _phase = Phase::Done;
            }
            _t0 = now;
            _view.invalidate(_view.panel());
        }
        break;

    case Phase::Done:
        if (elapsed >= UI_BOOT_DONE_MS)
            goHome();
        break;
    }
}
