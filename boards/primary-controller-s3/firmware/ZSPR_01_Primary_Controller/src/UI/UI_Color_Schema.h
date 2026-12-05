#pragma once

#include "zGFX.h"

// Every colour the UI uses, in one place. Change a value here and it changes everywhere.
// Screens, widgets and apps should use these names instead of rgb() literals.
namespace ui_color
{
    using zgfx::color_t;
    using zgfx::rgb;

    // ---- Background / foreground ------------------------------------------------------
    constexpr color_t Background = zgfx::colors::Black;       // every screen
    constexpr color_t Foreground = zgfx::colors::White;       // default drawing colour
    constexpr color_t Outline = zgfx::colors::LightGray;      // borders of panels, icons, buttons
    constexpr color_t OutlineDim = zgfx::colors::Gray;        // borders of disabled things
    constexpr color_t Grid = zgfx::colors::DarkGray;          // test pattern, separators

    // ---- Text -------------------------------------------------------------------------
    constexpr color_t TextTitle = zgfx::colors::White;        // screen titles, values
    constexpr color_t TextValue = zgfx::colors::White;
    constexpr color_t TextLabel = zgfx::colors::LightGray;    // names, captions, hints
    constexpr color_t TextDisabled = zgfx::colors::Gray;
    constexpr color_t TextHighlight = zgfx::colors::Yellow;   // results, attention

    // ---- Status -----------------------------------------------------------------------
    constexpr color_t Ok = zgfx::colors::Green;
    constexpr color_t Warn = zgfx::colors::Yellow;
    constexpr color_t Fail = zgfx::colors::Red;

    // ---- Buttons (the Home button and every other button use these) -------------------
    constexpr color_t ButtonText = zgfx::colors::White;
    constexpr color_t ButtonFace = rgb(40, 60, 110);
    constexpr color_t ButtonFacePressed = rgb(80, 110, 190);
    constexpr color_t ButtonBorder = zgfx::colors::LightGray;

    constexpr color_t ButtonDisabledText = zgfx::colors::Gray;
    constexpr color_t ButtonDisabledFace = zgfx::colors::DarkGray;
    constexpr color_t ButtonDisabledFacePressed = zgfx::colors::DarkGray;
    constexpr color_t ButtonDisabledBorder = zgfx::colors::Gray;

    // A selected / done item (picked list entry, captured limit).
    constexpr color_t ButtonSelectedFace = rgb(30, 120, 60);
    constexpr color_t ButtonSelectedFacePressed = rgb(50, 150, 90);
    constexpr color_t ButtonSelectedBorder = zgfx::colors::Green;

    // ---- Panels and pop-ups ------------------------------------------------------------
    constexpr color_t PanelFace = rgb(18, 24, 44);            // notification panel, overlays
    constexpr color_t PanelBorder = zgfx::colors::LightGray;
    constexpr color_t PanelTitle = zgfx::colors::LightGray;
    constexpr color_t BootPanelFace = rgb(10, 14, 28);
    constexpr color_t DialogFace = rgb(30, 36, 64);
    constexpr color_t DialogBorder = zgfx::colors::White;

    // ---- Home-screen app icons ---------------------------------------------------------
    constexpr color_t IconBorder = zgfx::colors::LightGray;
    constexpr color_t IconText = zgfx::colors::White;
    constexpr color_t IconTile = ButtonFace;                  // launcher tile behind an icon
    constexpr color_t IconUITest = rgb(20, 70, 50);
    constexpr color_t IconBottango = rgb(110, 40, 50);
    constexpr color_t IconServoId = rgb(110, 60, 20);
    constexpr color_t IconServoConfig = rgb(70, 40, 100);
    constexpr color_t IconJointLimits = rgb(30, 90, 80);
    constexpr color_t IconCalibration = rgb(100, 80, 20);
    constexpr color_t IconController = rgb(30, 60, 30);
    constexpr color_t IconAnimations = rgb(90, 30, 100);
    constexpr color_t IconAccent = zgfx::colors::Yellow;

    // ---- Dropdown ----------------------------------------------------------------------
    constexpr color_t DropdownFace = ButtonFace;
    constexpr color_t DropdownFacePressed = ButtonFacePressed;
    constexpr color_t DropdownSelected = ButtonSelectedFace;
    constexpr color_t DropdownListFace = zgfx::colors::Black;

    // ---- Slider ------------------------------------------------------------------------
    constexpr color_t SliderTrack = zgfx::colors::DarkGray;
    constexpr color_t SliderFill = ButtonSelectedFace;
    constexpr color_t SliderKnob = ButtonFacePressed;
    constexpr color_t SliderKnobPressed = zgfx::colors::White;
    constexpr color_t SliderBorder = zgfx::colors::LightGray;

    // ---- Controller widgets (joystick, trigger) --------------------------------------------
    constexpr color_t StickBase = zgfx::colors::DarkGray;
    constexpr color_t StickRing = zgfx::colors::LightGray;
    constexpr color_t StickKnob = ButtonFace;
    constexpr color_t StickKnobActive = ButtonFacePressed;

    // ---- Animation list ----------------------------------------------------------------
    constexpr color_t ListRowFace = PanelFace;
    constexpr color_t ListScrollTrack = zgfx::colors::DarkGray;
    constexpr color_t ListScrollThumb = zgfx::colors::LightGray;

    // ---- Gauges ------------------------------------------------------------------------
    constexpr color_t BarFill = zgfx::colors::Green;
    constexpr color_t BarBackground = zgfx::colors::Black;
    constexpr color_t BarBorder = zgfx::colors::LightGray;

    // Applies the standard button look to a zgfx::Button.
    inline void styleButton(zgfx::Button &b)
    {
        b.setColors(ButtonText, ButtonFace, ButtonFacePressed, ButtonBorder);
    }
    inline void styleButtonDisabled(zgfx::Button &b)
    {
        b.setColors(ButtonDisabledText, ButtonDisabledFace, ButtonDisabledFacePressed, ButtonDisabledBorder);
    }
    inline void styleButtonSelected(zgfx::Button &b)
    {
        b.setColors(ButtonText, ButtonSelectedFace, ButtonSelectedFacePressed, ButtonSelectedBorder);
    }
} // namespace ui_color
