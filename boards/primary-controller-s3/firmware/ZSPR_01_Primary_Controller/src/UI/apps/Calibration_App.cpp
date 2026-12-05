#include "Calibration_App.h"
#include "UI/UI_Color_Schema.h"
#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Dialog
// ---------------------------------------------------------------------------
Calibration_App::Dialog::Dialog() : zgfx::Widget(zgfx::Rect{0, 0, BOARD_TFT_WIDTH, BOARD_TFT_HEIGHT})
{
    setVisible(false); // not on a screen yet, so this only clears the flag
}

void Calibration_App::Dialog::setCallbacks(Callback onConfirm, Callback onCancel, void *user)
{
    _onConfirm = onConfirm;
    _onCancel = onCancel;
    _user = user;
}

zgfx::Rect Calibration_App::Dialog::box() const
{
    return zgfx::Rect{90, 170, 300, 150};
}

zgfx::Rect Calibration_App::Dialog::confirmRect() const
{
    const zgfx::Rect d = box();
    // Alone and centred, or left of Cancel when both show.
    return _hasCancel ? zgfx::Rect{(int16_t)(d.x + 20), (int16_t)(d.y + 100), 125, 38}
                      : zgfx::Rect{(int16_t)(d.x + 87), (int16_t)(d.y + 100), 125, 38};
}

zgfx::Rect Calibration_App::Dialog::cancelRect() const
{
    const zgfx::Rect d = box();
    return _hasConfirm ? zgfx::Rect{(int16_t)(d.x + 155), (int16_t)(d.y + 100), 125, 38}
                       : zgfx::Rect{(int16_t)(d.x + 87), (int16_t)(d.y + 100), 125, 38};
}

Calibration_App::Dialog::Hit Calibration_App::Dialog::hit(int x, int y) const
{
    if (_hasConfirm && confirmRect().contains(x, y))
        return Hit::Confirm;
    if (_hasCancel && cancelRect().contains(x, y))
        return Hit::Cancel;
    return Hit::None;
}

void Calibration_App::Dialog::show(const char *line1, zgfx::color_t color1, const char *line2, const char *line3,
                                   const char *confirmLabel, bool cancel)
{
    const bool hasConfirm = confirmLabel != nullptr;
    const bool changed = !_open || strcmp(_line1, line1) != 0 || strcmp(_line2, line2) != 0 || strcmp(_line3, line3) != 0 ||
                         _color1 != color1 || _hasConfirm != hasConfirm || _hasCancel != cancel ||
                         (hasConfirm && strcmp(_confirm, confirmLabel) != 0);
    if (!changed)
        return;
    snprintf(_line1, sizeof(_line1), "%s", line1);
    snprintf(_line2, sizeof(_line2), "%s", line2);
    snprintf(_line3, sizeof(_line3), "%s", line3);
    snprintf(_confirm, sizeof(_confirm), "%s", hasConfirm ? confirmLabel : "");
    _color1 = color1;
    _hasConfirm = hasConfirm;
    _hasCancel = cancel;
    if (!_open)
    {
        _open = true;
        setVisible(true);
    }
    invalidate(box());
}

void Calibration_App::Dialog::hide()
{
    if (!_open)
        return;
    _open = false;
    _down = Hit::None;
    setVisible(false);
}

void Calibration_App::Dialog::draw(zgfx::Canvas &c)
{
    using namespace zgfx;
    const Rect d = box();
    const int scale = 2;
    c.fillRoundRect(d, 14, ui_color::DialogFace);
    c.drawRoundRect(d, 14, ui_color::DialogBorder);

    const bool three = _line3[0] != '\0';
    c.drawText(d.x + (d.w - Canvas::textWidth(_line1, scale)) / 2, d.y + (three ? 14 : 22), _line1, _color1, scale);
    c.drawText(d.x + (d.w - Canvas::textWidth(_line2, scale)) / 2, d.y + (three ? 42 : 54), _line2, ui_color::TextLabel, scale);
    if (three)
        c.drawText(d.x + (d.w - Canvas::textWidth(_line3, scale)) / 2, d.y + 66, _line3, ui_color::TextLabel, scale);

    auto button = [&](const Rect &r, const char *label)
    {
        c.fillRoundRect(r, 8, ui_color::ButtonFace);
        c.drawRoundRect(r, 8, ui_color::ButtonBorder);
        c.drawText(r.x + (r.w - Canvas::textWidth(label, scale)) / 2, r.y + (r.h - 14) / 2, label, ui_color::ButtonText, scale);
    };
    if (_hasConfirm)
        button(confirmRect(), _confirm);
    if (_hasCancel)
        button(cancelRect(), "Cancel");
}

bool Calibration_App::Dialog::onTouch(const zgfx::TouchEvent &e)
{
    switch (e.type)
    {
    case zgfx::TouchEvent::Down:
        _down = hit(e.x, e.y);
        return true;
    case zgfx::TouchEvent::Move:
        return true;
    case zgfx::TouchEvent::Up:
    {
        const Hit h = hit(e.x, e.y);
        const Hit down = _down;
        _down = Hit::None;
        if (h != Hit::None && h == down)
        {
            Callback cb = h == Hit::Confirm ? _onConfirm : _onCancel;
            if (cb)
                cb(_user);
        }
        return true;
    }
    }
    return false;
}

// ---------------------------------------------------------------------------
// App
// ---------------------------------------------------------------------------
void Calibration_App::onStart()
{
    _screen.add(&_title);
    _screen.add(&_ears);
    _screen.add(&_left);
    _screen.add(&_right);
    _screen.add(&_clear);
    _screen.add(&_status);
    _screen.add(&_all);
    _screen.add(&_dialog); // over the buttons; the Home button (added after onStart) stays on top

    _ears.setOnClick(&Calibration_App::s_earsClicked, this);
    _left.setOnClick(&Calibration_App::s_leftClicked, this);
    _right.setOnClick(&Calibration_App::s_rightClicked, this);
    _all.setOnClick(&Calibration_App::s_allClicked, this);
    _clear.setOnClick(&Calibration_App::s_clearClicked, this);
    _dialog.setCallbacks(&Calibration_App::s_confirm, &Calibration_App::s_cancel, this);

    _ears.setScale(2);
    _left.setScale(2);
    _right.setScale(2);
    _all.setScale(2);
    _clear.setScale(2);
    updateButtons();
}

void Calibration_App::onEnter()
{
    _mode = Mode::None;
    _dialog.hide();
    setMessage("", ui_color::TextLabel);
    updateButtons();
}

// Leaving mid-run (Home): call it off, torque back on, nothing stored.
void Calibration_App::onExit()
{
    if (_mode == Mode::Running)
    {
        _procedure.calibrationAbort();
        _procedure.calibrationReset();
    }
    _mode = Mode::None;
    _dialog.hide();
}

// 64x64 launcher icon: a crosshair with a mark at each of the five button positions.
void Calibration_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconCalibration);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    c.drawHLine(12, 32, 40, ui_color::IconText);
    c.drawVLine(32, 12, 40, ui_color::IconText);
    c.fillCircle(32, 32, 6, ui_color::IconAccent); // centre
    c.fillCircle(32, 12, 4, ui_color::IconText);   // north
    c.fillCircle(14, 20, 4, ui_color::IconText);   // north-west
    c.fillCircle(50, 20, 4, ui_color::IconText);   // north-east
    c.fillCircle(32, 52, 4, ui_color::IconText);   // south
}

void Calibration_App::setMessage(const char *text, zgfx::color_t color)
{
    _status.setColors(color, ui_color::Background);
    _status.setText(text);
}

// A calibrate button works when its group has a servo to calibrate; none work while a pop-up
// is up. Clear only needs the servo module.
void Calibration_App::updateButtons()
{
    const bool idle = _mode == Mode::None;
    auto look = [](zgfx::Button &b, bool enabled)
    {
        if (enabled)
            ui_color::styleButton(b);
        else
            ui_color::styleButtonDisabled(b);
    };
    look(_ears, idle && _procedure.calibrationAvailable(CalGroup::Ears));
    look(_left, idle && _procedure.calibrationAvailable(CalGroup::LeftArm));
    look(_right, idle && _procedure.calibrationAvailable(CalGroup::RightArm));
    look(_all, idle && _procedure.calibrationAvailable(CalGroup::All));
    look(_clear, idle && _robot.servo != nullptr);
}

void Calibration_App::startRun(CalGroup group)
{
    if (_mode != Mode::None)
        return;
    if (!_procedure.calibrationStart(group))
    {
        setMessage("Nothing to calibrate", ui_color::Fail);
        return;
    }
    _group = group;
    _mode = Mode::Running;
    _shownSecs = -1;
    char text[zgfx::Label::MAX_TEXT];
    snprintf(text, sizeof(text), "Calibrating %s", Robot_Protocol::calibrationGroupName(group));
    setMessage(text, ui_color::TextHighlight);
    followRun(); // shows the warning at once
    updateButtons();
}

void Calibration_App::askClear()
{
    if (_mode != Mode::None || !_robot.servo)
        return;
    _mode = Mode::ConfirmClear;
    _dialog.show("Clear calibration?", ui_color::TextTitle, "All values reset to 0", "", "Confirm", true);
    updateButtons();
}

void Calibration_App::confirm()
{
    if (_mode == Mode::ConfirmClear)
    {
        _mode = Mode::None;
        _dialog.hide();
        if (_procedure.clearCalibration())
            setMessage("Calibration cleared", ui_color::Ok);
        else
            setMessage("Cleared, erase failed", ui_color::Warn);
        updateButtons();
        return;
    }
    if (_mode != Mode::Running)
        return;
    switch (_procedure.calibrationState())
    {
    case CalState::Warning:
        _procedure.calibrationContinue(); // 3 s countdown, then the servos move
        break;
    case CalState::Released:
        _procedure.calibrationConfirm(); // torque on, positions read, offsets saved
        break;
    case CalState::Failed:
        _procedure.calibrationReset();
        _mode = Mode::None;
        _dialog.hide();
        setMessage("Calibration failed", ui_color::Fail);
        updateButtons();
        break;
    default:
        break;
    }
}

void Calibration_App::cancel()
{
    if (_mode == Mode::ConfirmClear)
    {
        _mode = Mode::None;
        _dialog.hide();
        updateButtons();
        return;
    }
    if (_mode == Mode::Running)
        _procedure.calibrationAbort(); // Warning / Countdown: nothing has moved yet
}

// Follows the calibration task: the pop-up shows its state, and ends with it.
void Calibration_App::followRun()
{
    if (_mode != Mode::Running)
        return;
    char num[24];
    switch (_procedure.calibrationState())
    {
    case CalState::Idle: // called off (or Bottango took the bus)
        _mode = Mode::None;
        _dialog.hide();
        setMessage("Calibration stopped", ui_color::TextLabel);
        updateButtons();
        break;
    case CalState::Done:
        _procedure.calibrationReset();
        _mode = Mode::None;
        _dialog.hide();
        setMessage("Calibration saved", ui_color::Ok);
        updateButtons();
        break;
    case CalState::Warning:
        _dialog.show("WARNING", ui_color::Fail, "Remove fingers and", "parts from servos", "Continue", true);
        break;
    case CalState::Countdown:
        _shownSecs = countdownSecs();
        snprintf(num, sizeof(num), "Moving in %d", _shownSecs);
        _dialog.show(num, ui_color::Warn, "Keep clear", "", nullptr, true);
        break;
    case CalState::Moving:
    case CalState::Settling:
        _dialog.show("Calibrating...", ui_color::Warn, "Moving slowly", "", nullptr, false);
        break;
    case CalState::Released:
        _dialog.show("Calibration Complete", ui_color::Ok, "Set pose, then Confirm", "", "Confirm", false);
        break;
    case CalState::Failed:
        _dialog.show("Calibration failed", ui_color::Fail, "A servo didn't answer", "", "OK", false);
        break;
    default: // Releasing / Finishing
        _dialog.show("Calibrating...", ui_color::Warn, "Please wait", "", nullptr, false);
        break;
    }
}

void Calibration_App::refresh()
{
    followRun();
}
