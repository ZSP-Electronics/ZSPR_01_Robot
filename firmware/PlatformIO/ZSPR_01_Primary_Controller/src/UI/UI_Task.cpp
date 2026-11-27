#include "UI_Task.h"
#include <esp_task_wdt.h>
#include <cstring>
#include "UI_Apps.h" // after the system headers: the face library defines short global names

bool UI_Task::start()
{
    if (!_robot.display || !_robot.display->initialized())
    {
        return false;
    }

    BaseType_t created = xTaskCreatePinnedToCore(&UI_Task::s_task, "ui", UI_TASK_STACK_BYTES, this,
                                                 UI_TASK_PRIORITY, &_task, UI_TASK_CORE);
    return created == pdPASS;
}

void UI_Task::s_task(void *arg)
{
    static_cast<UI_Task *>(arg)->run();
}

void UI_Task::clearBuffers()
{
    // Both buffers start undefined; clear them so the first present() isn't noise.
    // (Each screen redraws everything on its first two frames anyway.)
    Display_Module *display = _robot.display;
    for (uint8_t i = 0; i < display->frameBufferCount(); i++)
    {
        uint16_t *fb = display->frameBuffer(i);
        if (fb)
            memset(fb, 0, (size_t)_width * _height * sizeof(uint16_t));
    }
}

// Draws the same pattern into every frame buffer and never touches them again, so
// anything that moves, repeats or shifts afterwards comes from scan-out, not drawing.
//   - 40 px grid: repeated or sideways-shifted bands show as broken grid lines
//   - diagonals: a horizontal shift shows as a kink
//   - R/G/B bars along the top: colour order and bit wiring
//   - two 130x160 white rounded rects where the eyes sit
void UI_Task::runTestPattern()
{
    Display_Module *display = _robot.display;
    const int16_t w = (int16_t)_width, h = (int16_t)_height;

    for (uint8_t i = 0; i < display->frameBufferCount(); i++)
    {
        uint16_t *fb = display->frameBuffer(i);
        if (!fb)
            continue;
        zgfx::Canvas c(fb, w, h);
        c.clear(zgfx::colors::Black);
        for (int x = 0; x < w; x += 40)
            c.drawVLine(x, 0, h, zgfx::colors::DarkGray);
        for (int y = 0; y < h; y += 40)
            c.drawHLine(0, y, w, zgfx::colors::DarkGray);
        c.drawLine(0, 0, w - 1, h - 1, zgfx::colors::Yellow);
        c.drawLine(w - 1, 0, 0, h - 1, zgfx::colors::Yellow);
        c.fillRect({120, 80, 80, 30}, zgfx::colors::Red);
        c.fillRect({200, 80, 80, 30}, zgfx::colors::Green);
        c.fillRect({280, 80, 80, 30}, zgfx::colors::Blue);
        c.fillRoundRect({(int16_t)(w / 2 - 20 - 130), (int16_t)(h / 2 - 80), 130, 160}, 40, zgfx::colors::White);
        c.fillRoundRect({(int16_t)(w / 2 + 21), (int16_t)(h / 2 - 80), 130, 160}, 40, zgfx::colors::White);
        c.drawText(170, 380, "TEST", zgfx::colors::Cyan, 5);
    }
    display->present();

    while (1)
    {
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// Runs in this task. Redraws the new screen in full (two frames, one per buffer).
void UI_Task::switchTo(UI_Base *next)
{
    if (!next || next == _active)
        return;
    if (_active)
        _active->exit();
    _active = next;
    _active->enter();
}

// Overlay icon taps and app Home buttons set a request; act on it between events.
void UI_Task::handleNavigation()
{
    if (UI_Base *app = _active->takeLaunch())
        switchTo(app);
    else if (_active->takeHome())
        switchTo(&_home);
}

void UI_Task::drawFrame()
{
    Display_Module *display = _robot.display;
    uint16_t *fb = display->backBuffer();
    if (!fb)
        return;
    if (_active->frame(fb, _width, _height, _scratch, _scratch ? UI_SCRATCH_PIXELS : 0))
    {
        display->present(); // waits for vsync, so a changing screen paces itself
    }
    _active->endFrame(); // the tracker needs this after every frame, drawn or not
}

void UI_Task::run()
{
    Display_Module *display = _robot.display;

    esp_task_wdt_add(nullptr);

    _width = display->width();
    _height = display->height();

    clearBuffers();

    // Internal RAM, so redraws do their clearing and overdraw here and the PSRAM frame
    // buffer the display streams from only gets the finished pixels. Without it (out of
    // internal RAM) frames are drawn straight into the frame buffer.
    _scratch = (uint16_t *)heap_caps_malloc(UI_SCRATCH_PIXELS * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

#if UI_TEST_PATTERN
    runTestPattern();
#endif

    // Boot sequence first (logo, module results), so the display has something on it while
    // the rest of the UI is built. It hands over to the home screen by itself.
    _boot.begin();
    switchTo(&_boot);
    drawFrame();
    drawFrame(); // two buffers

    // Declared in UI_Apps.h. Apps first: the home screen renders their icons in begin().
    ui_register_apps(_robot, _procedure, _home);
    // This task is already on the watchdog and runs below the HAL tasks on its
    // core, so feed it between the slower one-off setup steps.
    esp_task_wdt_reset();
    for (uint8_t i = 0; i < _home.appCount(); i++)
    {
        _home.app(i)->begin();
        esp_task_wdt_reset();
    }
    _home.begin();
    esp_task_wdt_reset();
    _boot.restart(); // the logo gets its full time, not what is left after the setup above

    QueueHandle_t touchQ = display->touchQueue();
    TickType_t lastWake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(UI_TASK_PERIOD_MS);

    while (1)
    {
        // Input first, so the frame reflects it.
        TouchEvent ev;
        while (touchQ && xQueueReceive(touchQ, &ev, 0) == pdTRUE)
        {
            _active->touch(ev);
            handleNavigation();
        }

        drawFrame();
        handleNavigation(); // the boot screen finishes on a timer, not a touch

        esp_task_wdt_reset();

        if (xTaskDelayUntil(&lastWake, period) == pdFALSE)
        {
            vTaskDelay(1);
            lastWake = xTaskGetTickCount();
        }
    }
}
