# Pre-build script: adapts the unmodified BottangoArduinoDriver library to the ZSPR robot,
# without patching it (see lib/ZSPR_Bottango_Driver).
#
#  1. Force-includes ZSPR_Servo_Shim.h into the BottangoArduinoDriver and ZSPR_Bottango_Driver
#     sources only (the shim pulls in Arduino.h, which breaks other libraries). It defines
#     ESP32Servo's include guard, so PinServoEffector.h skips ESP32Servo.h and drives bus servos through the
#     shim's Servo class instead.
#  2. Wraps BasicCommands::reboot() at link time (--wrap). BottangoCore::stop() calls it to
#     reset the board when the app sends "stop"; the wrapper in ZSPR_Bottango_Driver.cpp
#     lets that call return so the robot goes back to CLI mode instead.
import os

Import("env")

shim = os.path.join(env.subst("$PROJECT_DIR"), "lib", "ZSPR_Bottango_Driver", "ZSPR_Servo_Shim.h")


def force_shim(env, node):
    return env.Object(node, CXXFLAGS=env["CXXFLAGS"] + ["-include", shim])


env.AddBuildMiddleware(force_shim, "*BottangoArduinoDriver*.cpp")
env.AddBuildMiddleware(force_shim, "*ZSPR_Bottango_*.cpp")
env.Append(LINKFLAGS=["-Wl,--wrap=_ZN13BasicCommands6rebootEb"])  # BasicCommands::reboot(bool)
