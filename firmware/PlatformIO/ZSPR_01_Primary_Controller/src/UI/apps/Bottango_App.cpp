#include "Bottango_App.h"
#include "UI/UI_Color_Schema.h"

void Bottango_App::onStart()
{
    _screen.add(&_title);
    _screen.add(&_modeLabel);
    _screen.add(&_bottangoBtn);

    _bottangoBtn.setOnClick(&Bottango_App::s_clicked, this);
    _bottangoBtn.setScale(3);
    ui_color::styleButton(_bottangoBtn);

    // Without Bottango compiled in there is nothing for the button to do.
    if (!_robot.bottango || !_robot.bottango->enabled())
    {
        _bottangoBtn.setVisible(false);
        _modeLabel.setText("Bottango not enabled");
    }
}

// 64x64 launcher icon: a "B" on a tile.
void Bottango_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBottango);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    const int scale = 5;
    c.drawText((ICON_SIZE - Canvas::textWidth("B", scale)) / 2, (ICON_SIZE - Canvas::textHeight("B", scale)) / 2, "B",
               ui_color::IconText, scale);
}

void Bottango_App::refresh()
{
    if (!_robot.bottango || !_robot.bottango->enabled())
        return;
    // Serial port owner
    const bool bottango = _robot.mode() == ControlMode::Bottango;
    _modeLabel.setText(bottango ? "Mode: Bottango (CLI off)" : "Mode: CLI");
    _bottangoBtn.setLabel(bottango ? "Stop Bottango" : "Bottango");
}

void Bottango_App::s_clicked(void *self)
{
    static_cast<Bottango_App *>(self)->toggleBottango();
}

// Runs in the UI task (from Screen::touch). Leaving Bottango mode waits up to a
// second for the Bottango task to stop; the watchdog is fed inside set_mode().
void Bottango_App::toggleBottango()
{
    _robot.set_mode(_robot.mode() == ControlMode::Cli ? ControlMode::Bottango : ControlMode::Cli);
}
