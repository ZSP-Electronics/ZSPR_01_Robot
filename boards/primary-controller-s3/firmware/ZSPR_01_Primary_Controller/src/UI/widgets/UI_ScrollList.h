#pragma once

#include <string.h>
#include "UI/UI_Color_Schema.h"
#include "zGFX.h"

// A vertical list of rows, each a name with a Run button on its right. Shows at most
// `visibleRows` rows; with more items the list scrolls: drag it up or down (a thin bar on
// the right shows the position). Tapping a row's Run button calls the run callback with
// the item's index. One item can be marked "running": its button reads "Stop" and is lit.
//
// The widget's bounds are the list window: height = visibleRows * rowHeight.
class UI_ScrollList : public zgfx::Widget
{
public:
    using RunCallback = void (*)(void *user, int index);
    static constexpr int MAX_NAME = 28;
    static constexpr int MAX_ITEMS = 32;

    UI_ScrollList(const zgfx::Rect &r, int visibleRows)
        : zgfx::Widget(r), _visible(visibleRows < 1 ? 1 : visibleRows), _rowH(r.h / (visibleRows < 1 ? 1 : visibleRows))
    {
    }

    // Replaces the item names (copied). Keeps the scroll position where possible.
    void setItems(int count, const char *(*nameOf)(void *user, int index), void *user)
    {
        _count = count > MAX_ITEMS ? MAX_ITEMS : (count < 0 ? 0 : count);
        for (int i = 0; i < _count; i++)
        {
            strncpy(_names[i], nameOf(user, i), MAX_NAME - 1);
            _names[i][MAX_NAME - 1] = '\0';
        }
        _offset = clampOffset(_offset);
        invalidate();
    }

    void setOnRun(RunCallback cb, void *user)
    {
        _cb = cb;
        _user = user;
    }

    // The item shown as running, -1 for none.
    void setRunning(int index)
    {
        if (index == _running)
            return;
        _running = index;
        invalidate();
    }

    int count() const { return _count; }
    int visibleRows() const { return _visible; }
    bool scrolls() const { return _count > _visible; }
    int scrollOffset() const { return _offset; } // px
    // First row that is at least partly shown.
    int firstVisibleRow() const { return _offset / _rowH; }

    void draw(zgfx::Canvas &c) override
    {
        using namespace zgfx;
        const Rect saved = c.clip();
        c.setClip(saved.intersect(_bounds)); // rows scrolled past the edge must not spill out
        c.fillRect(_bounds, ui_color::Background);

        const int barW = scrolls() ? 6 : 0;
        const int first = firstVisibleRow();
        for (int i = first; i < _count && i <= first + _visible; i++)
        {
            const int y = _bounds.y + i * _rowH - _offset;
            const Rect row{_bounds.x, (int16_t)(y + 2), (int16_t)(_bounds.w - barW - 4), (int16_t)(_rowH - 4)};
            c.fillRoundRect(row, 8, ui_color::ListRowFace);
            c.drawRoundRect(row, 8, ui_color::PanelBorder);
            const int scale = 2;
            c.drawText(row.x + 12, y + (_rowH - Canvas::textHeight(_names[i], scale)) / 2, _names[i], ui_color::TextTitle, scale);

            const bool running = (i == _running);
            const Rect b = runRect(i);
            const bool pressed = (_down == i && _downOnButton && !_dragging);
            c.fillRoundRect(b, 6, running ? ui_color::Fail : (pressed ? ui_color::ButtonFacePressed : ui_color::ButtonFace));
            c.drawRoundRect(b, 6, ui_color::ButtonBorder);
            const char *label = running ? "Stop" : "Run";
            c.drawText(b.x + (b.w - Canvas::textWidth(label, 2)) / 2, b.y + (b.h - Canvas::textHeight(label, 2)) / 2, label,
                       ui_color::ButtonText, 2);
        }

        if (scrolls())
        {
            const int trackX = _bounds.x + _bounds.w - barW;
            c.fillRoundRect(Rect{(int16_t)trackX, _bounds.y, (int16_t)barW, _bounds.h}, 3, ui_color::ListScrollTrack);
            const int total = _count * _rowH;
            const int thumbH = max(12, _bounds.h * _bounds.h / total);
            const int range = total - _bounds.h;
            const int thumbY = _bounds.y + (range > 0 ? (_bounds.h - thumbH) * _offset / range : 0);
            c.fillRoundRect(Rect{(int16_t)trackX, (int16_t)thumbY, (int16_t)barW, (int16_t)thumbH}, 3, ui_color::ListScrollThumb);
        }
        c.setClip(saved);
    }

    bool onTouch(const zgfx::TouchEvent &e) override
    {
        switch (e.type)
        {
        case zgfx::TouchEvent::Down:
            _startY = _lastY = e.y;
            _dragging = false;
            _down = rowAt(e.x, e.y);
            _downOnButton = _down >= 0 && runRect(_down).contains(e.x, e.y);
            if (_downOnButton)
                invalidate();
            return true;
        case zgfx::TouchEvent::Move:
            if (!_dragging && abs(e.y - _startY) > DRAG_PX)
            {
                _dragging = true;
                if (_downOnButton)
                    invalidate(); // un-press the button
            }
            if (_dragging)
            {
                const int next = clampOffset(_offset - (e.y - _lastY));
                _lastY = e.y;
                if (next != _offset)
                {
                    _offset = next;
                    invalidate();
                }
            }
            return true;
        case zgfx::TouchEvent::Up:
        {
            const bool fire = !_dragging && _down >= 0 && _downOnButton && runRect(_down).contains(e.x, e.y);
            const int index = _down;
            _down = -1;
            _downOnButton = false;
            _dragging = false;
            invalidate();
            if (fire && _cb)
                _cb(_user, index);
            return true;
        }
        }
        return false;
    }

private:
    static constexpr int DRAG_PX = 8; // finger travel before a touch becomes a scroll

    int _visible;
    int _rowH;
    int _count = 0;
    char _names[MAX_ITEMS][MAX_NAME] = {};
    int _offset = 0; // px scrolled
    int _running = -1;
    RunCallback _cb = nullptr;
    void *_user = nullptr;

    int _down = -1;
    bool _downOnButton = false;
    bool _dragging = false;
    int _startY = 0, _lastY = 0;

    int clampOffset(int o) const
    {
        const int maxOff = _count * _rowH - _bounds.h;
        return o < 0 ? 0 : (o > maxOff ? (maxOff > 0 ? maxOff : 0) : o);
    }

    // Item under a screen point, -1 for none.
    int rowAt(int x, int y) const
    {
        if (!_bounds.contains(x, y))
            return -1;
        const int i = (y - _bounds.y + _offset) / _rowH;
        return i < _count ? i : -1;
    }

    zgfx::Rect runRect(int i) const
    {
        const int barW = scrolls() ? 6 : 0;
        const int y = _bounds.y + i * _rowH - _offset;
        return zgfx::Rect{(int16_t)(_bounds.x + _bounds.w - barW - 4 - 90), (int16_t)(y + 8), 82, (int16_t)(_rowH - 16)};
    }
};
