#include "Animations_App.h"
#include <stdio.h>

void Animations_App::onStart()
{
    _screen.add(&_title);
    _screen.add(&_list);
    _screen.add(&_status);

    _list.setOnRun(&Animations_App::s_run, this);
    _list.setItems(_procedure.animationCount(), &Animations_App::s_name, this);
}

void Animations_App::onEnter()
{
    _refused = false;
}

// 64x64 launcher icon: a play triangle over list lines.
void Animations_App::drawIcon(zgfx::Canvas &c)
{
    using namespace zgfx;
    c.fillRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconAnimations);
    c.drawRoundRect({0, 0, ICON_SIZE, ICON_SIZE}, 12, ui_color::IconBorder);
    c.fillRect(Rect{10, 14, 44, 6}, ui_color::IconText);
    c.fillRect(Rect{10, 26, 44, 6}, ui_color::IconText);
    c.fillTriangle(22, 38, 22, 56, 40, 47, ui_color::IconAccent);
}

const char *Animations_App::s_name(void *self, int index)
{
    return static_cast<Animations_App *>(self)->_procedure.animationName((uint8_t)index);
}

void Animations_App::s_run(void *self, int index)
{
    static_cast<Animations_App *>(self)->run(index);
}

// Run on a stopped row starts it; Run on the running row (shown as Stop) stops it.
void Animations_App::run(int index)
{
    if (_procedure.animationRunning() && _procedure.animationCurrent() == index)
    {
        _procedure.animationStop();
        _refused = false;
    }
    else
    {
        _refused = !_procedure.animationPlay((uint8_t)index, false);
    }
}

void Animations_App::refresh()
{
    const int cur = _procedure.animationRunning() ? _procedure.animationCurrent() : -1;
    _list.setRunning(cur);

    char text[zgfx::Label::MAX_TEXT];
    if (cur >= 0)
        snprintf(text, sizeof(text), "Playing %u%%", (unsigned)(_procedure.animationProgress() / 10));
    else if (_refused)
        snprintf(text, sizeof(text), "Servos busy");
    else
        snprintf(text, sizeof(text), "%d animations", _list.count());
    _status.setText(text);
}
