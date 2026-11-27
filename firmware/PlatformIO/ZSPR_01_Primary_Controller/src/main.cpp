#include <Arduino.h>
#include "HAL_Robot_Module.h"
#include "Robot_Protocol.h"
#include "UI/UI_Task.h"

HAL_Robot_Module robot;
Robot_Protocol protocol(robot);
UI_Task ui(robot, protocol);

void setup()
{
  robot.init();      // hardware: pins, buses, modules and their tasks
  protocol.begin(); // robot control: loads calibration/limits, starts the robot task
  ui.start();
}

void loop()
{
  robot.update();
}
