#pragma once

#include "UI_Base.h"

// Boot sequence, shown once after the display is up and then replaced by the home screen:
//   1. the ZSP Electronics logo for UI_BOOT_LOGO_MS
//   2. a pop-up over the logo listing every enabled module. Each module appears as
//      "Initializing" for UI_BOOT_INIT_MS, then shows a green OK or a red FAIL (the
//      module's initialized() flag)
//   3. "Booting complete. Running main program" for UI_BOOT_DONE_MS, then the home screen
//
// The modules have already been set up by the time the display is running (robot.init()
// finishes first), so the pop-up replays their results one at a time. It takes no input.
#define UI_BOOT_LOGO_MS 1500
#define UI_BOOT_INIT_MS 500
#define UI_BOOT_DONE_MS 4000

class UI_Boot : public UI_Base
{
public:
    UI_Boot(HAL_Robot_Module &robot, Robot_Protocol &procedure)
        : UI_Base(robot, procedure, "Boot", {0, 0}), _view(*this) {}

    // Starts the timeline from now. Call once the screen is on show, after any slow setup
    // that would otherwise eat into the logo time.
    void restart();

protected:
    void onStart() override;
    void onEnter() override;
    void refresh() override;
    bool hasHomeButton() const override { return false; }

private:
    static constexpr uint8_t MAX_ITEMS = 13; // 10 modules + 3 stored-data rows

    enum class Phase : uint8_t
    {
        Logo,
        Modules,
        Done
    };

    struct Item
    {
        const char *name;
        bool ok;
        bool stored; // a stored-data row: shows Loaded / Default instead of OK / FAIL
    };

    class View : public zgfx::Widget
    {
    public:
        explicit View(UI_Boot &owner);
        void draw(zgfx::Canvas &c) override;
        bool opaque() const override { return true; } // the logo covers the whole screen
        zgfx::Rect panel() const;
        int rowH() const;

    private:
        UI_Boot &_o;
    };

    View _view;
    Item _items[MAX_ITEMS] = {};
    uint8_t _count = 0;
    Phase _phase = Phase::Logo;
    uint32_t _t0 = 0;       // start of the current phase, or of the current module's step
    uint8_t _cur = 0;       // module being shown (initializing, or the last to show a result)
    uint8_t _resolved = 0;  // modules that show a result so far

    void addItem(const char *name, const Universal_Module *module);
    void addStored(const char *name, bool loaded);
    void collect();
};
