#pragma once

#include <stdint.h>

// How code outside the robot task (UI, CLI, a radio) plays the robot's stored animations.
// Robot_Protocol implements it and plays the animation data in
// animations/AnimationCommands_animations.h (exported from Bottango) on the joints.
//
// Animations are numbered 0..animationCount()-1, in the order of that file. Every call is
// safe from any task: the robot task does the playing.
class Animation_Interface
{
public:
    virtual ~Animation_Interface() = default;

    virtual uint8_t animationCount() const = 0;
    // Name as authored in Bottango; "" for an index out of range.
    virtual const char *animationName(uint8_t index) const = 0;
    // One pass, ms; with looping the last pass is repeated until stopped.
    virtual uint32_t animationDurationMs(uint8_t index, bool loop = false) const = 0;

    // Starts an animation (replacing a running one). Refused (false) when the index is out
    // of range or the joints are not free (Bottango mode, calibration, limit capture).
    // loop = true plays the animation's loop section after it and repeats until
    // animationStop(); false plays it once and holds the last pose.
    virtual bool animationPlay(uint8_t index, bool loop = false) = 0;
    // Stops where the joints are. Does nothing if none is running.
    virtual void animationStop() = 0;
    virtual bool animationRunning() const = 0;
    // Index of the running animation, -1 if none.
    virtual int animationCurrent() const = 0;
    // 0..1000 through the current pass of the running animation, 0 if none.
    virtual uint16_t animationProgress() const = 0;
};
