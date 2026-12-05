# ZSPR-01 Primary Controller: Execution Flow

Target: ESP32-S3 on Arduino and FreeRTOS. This is based on a read of the source. It has not been built or run, so the timing is not verified.

Not read in detail: `Battery_Module`, `Current_Module`, `IMU_Module` and the Bottango driver shim (described at interface level only). The `display` task's core and period come from constants that were not opened.

---

## Phase 0: before `setup()` runs (static construction)

Four globals in `src/main.cpp` and `HAL_Robot_Module.cpp` are built before Arduino calls `setup()`:

1. **`HAL_Robot_Module robot`** (`HAL_Robot_Module.cpp:20`). Its constructor creates the six "peripheral" modules on the heap and stores them in `_modules[]`:
   - Current (INA232), IMU, ToF, SD card, Battery and Cap touch.
   - Each gets its `ENABLE_*` flag from `peripheral_config.h`.
   - Currently ToF, SD and Cap touch are `0`, so they exist but are disabled.
   - Each `Universal_Module` constructor also creates a recursive mutex.
2. **`expander`** (`HAL_Robot_Module.cpp:15`) is the global KTS1622 I/O expander object. Every `board_pinMode` and `board_digitalWrite` call in the code goes through it.
3. **`Robot_Protocol procedure(robot)`**:
   - Creates its mutex.
   - Fills the per-joint min and max limit arrays with defaults (0 to 1023).
4. **`UI_Task ui(robot, procedure)`** is also constructed here.

---

## Phase 1: `setup()` (runs on the Arduino loop task, core 1)

### 1a. `robot.init()` (`HAL_Robot_Module.cpp:32`)

1. Creates the four always-present modules (only Bottango has an ENABLE flag):
   - `Display_Module`.
   - `Servo_Module`, given the default slot-to-bus-ID table `SERVO_SLOT_ID`.
   - `CLI_Module`, bound to USB `Serial`.
   - `Bottango_Module`. It registers `s_bottangoStopped` as its "I stopped on my own" callback.
2. **`hardware_setup()`** (line 98) brings the hardware up in this order:
   1. `Serial.begin(115200)` starts the USB CDC port.
   2. `Wire.begin` at 400 kHz starts I²C.
   3. Releases the expander reset and calls `expander.begin()`.
   4. Sets the direction of about 28 pins on the expander (ToF, TFT, touch, SD, power, LEDs, charger, current alerts, regulator enable).
   5. Holds the ToF chip-select and SD chip-select HIGH so only the display owns SPI.
   6. **`display->run_setup()`**:
      - Brings up the RGB panel with 2 frame buffers (`panel.begin`).
      - Creates the 16-slot touch event queue.
      - Initializes the GT911 touch controller on I²C.
   7. `SPI.begin(...)` starts the shared SPI bus.
   8. **`servo->run_setup()`**:
      - Opens `Serial1` at 1 Mbaud for the half-duplex servo bus.
      - Calls `rescanSlots()`, which pings each slot's ID and records the servo type and position. Unanswered slots get `ServoType = -1`.
   9. If Bottango is enabled, `bottango->run_setup()` only marks it initialized. `BottangoCore` is not started yet.
   10. Registers the modules with the CLI by name, then calls `cli->run_setup()`. That registers the commands `help`, `test_periph`, `ping`, `reset_reason` and `servo_cal_get/set/clear`.
   11. Attaches the Current module as the Battery module's current source.
   12. Loops over the six peripheral modules and calls `run_setup()` on each enabled one. The result goes into `_module_ok[i]`.
3. **Creates the HAL FreeRTOS tasks.** Each is created only if its module initialized.

| Task | Core | Priority | Period | Body |
|---|---|---|---|---|
| `peripherals` | 0 | 2 | 10 ms | Calls `run_update()` on all enabled peripheral modules, blinks the LED at 1 Hz, feeds the watchdog |
| `cli` | 0 | 1 | 10 ms | `cli->run_update()` |
| `display` | per `DISPLAY_TASK_CORE` | per `DISPLAY_TASK_PRIORITY` | `DISPLAY_TASK_PERIOD_MS` | Polls touch via `display->run_update()` |
| `servo` | 1 | 2 | 20 ms | `servo->run_update()`, which polls feedback from every found servo |
| `bottango` | 1 | 2 | 1 ms active, 50 ms idle | `bottango->run_update()` |

Each task subscribes itself to the task watchdog (TWDT) and uses `xTaskDelayUntil` for a fixed rate. If a pass overruns, it yields one tick so the idle task can still feed its own watchdog.

### 1b. `procedure.begin()` (`Robot_Protocol.cpp:24`)

1. `Robot_Protocol::manual` (`Manual_Operation`) holds the shared "virtual gamepad" (`Master_Controller`), zeroed at construction. The UI, a radio or the CLI write it with `manual.setInput()`.
2. Turns on `servoOverride`, so the servo poll skips slots 0 and 1, the ST wheel servos.
3. Loads saved data from NVS:
   - `servo->loadServoIds()` loads the saved ID list and re-scans the slots.
   - `servo->loadCalibration()` loads per-servo calibration offsets and sets `calibration_loaded`.
   - `loadStored()` loads the `servo_min` and `servo_max` joint limits and validates them.
4. `pushLimits()` copies the joint limits into the servo module. After this, every position write is clamped, whoever sends it.
5. Creates the `robot` task (core 1, priority 2, 20 ms).

### 1c. `ui.start()` (`UI_Task.cpp:6`)

It creates the `ui` task on core 1 at priority 1. It returns false and does nothing if the display failed to initialize.

---

## Phase 2: `loop()`

`loop()` (`main.cpp:18`) only calls `robot.update()`, which does `vTaskDelay(100)`. All the real work is in the tasks.

---

## Phase 3: steady state, with all tasks running at once

### The UI task startup sequence (`UI_Task::run`, line 109)

1. Reads the display width and height, then clears both frame buffers.
2. Allocates a scratch buffer in internal RAM. Redraws are composited there so the PSRAM frame buffer only receives finished pixels.
3. Starts the boot screen:
   - Calls `_boot.begin()` and `switchTo(&_boot)`.
   - Draws two frames, one per buffer.
4. `ui_register_apps()` instantiates every app in `UI_APP_LIST` (UITest, ServoId, ServoConfig, JointLimits, Bottango and Arms) and registers each with the home screen.
5. Calls `begin()` on each app and then on the home screen. Home creates the robot face widget and attaches the notification panel and app overlay.
6. `_boot.restart()` resets the boot timers so the logo gets its full time.

### The UI task loop (every 20 ms)

1. **Input.** Drains `touchQueue` and passes each event to `_active->touch()`. That feeds the widget tree and also runs swipe detection. Then it calls `handleNavigation()`.
2. **Draw.** `drawFrame()` gets the back buffer and calls `_active->frame()`:
   - It runs `refresh()` first. The base class does nothing.
   - On the boot screen it advances the Logo, Modules and Done phases on timers, ending with `goHome()`.
   - On the home screen it ticks the face animation, but freezes it while a panel is open.
   - Then it renders the widgets. If something changed, `display->present()` flips the buffers at vsync.
   - `endFrame()` runs after every frame.
3. **Navigate.** `handleNavigation()` checks whether the active screen requested a launch or Home, and calls `switchTo()`, which runs `exit()` on the old screen and `enter()` on the new one.
4. Feeds the watchdog, then waits for the next period.

**Navigation on the home screen:**
- Swipe up opens the app overlay, or closes the status panel.
- Swipe down opens the status panel, or closes the overlay.
- A swipe is ignored while calibration is modal.
- Tapping an app icon sets a launch request, and the UI task switches to that app.

### Touch pipeline

The display task polls the GT911 every `_touch_poll_ms`:
1. It matches fingers by track ID against the previous poll.
2. It posts `Down`, `Move` or `Up` events to the queue.
3. The UI task reads that queue.

### The robot task loop (every 20 ms): `step()`

1. `stepCalibration()` first: a calibration run takes the servos.
2. **`stepAnimation()`** takes a start or stop request (`animationPlay()` / `animationStop()`, from any task). A running animation drives each motor: per motor the curve row with the latest start at or before `now + ANIM_LOOKAHEAD_MS` (2 periods), evaluated as a cubic Bezier (movement 0..8192 mapped to 0..1023). The position is written with `writePositionAt(slot, pos, moveMs, 0)`, where `moveMs` is the look-ahead (for SC servos the module's "speed" argument is the `WritePos` Time field, in ms), so each servo covers the curve in straight segments over the animation's own timing. Written only when the target changes. Starting one stops the treads. It ends on its own after the last curve (holding the pose) or when `controlAllowed()` goes false.
3. If no animation is running and `controlAllowed()`, **`manual.step()`** runs. `controlAllowed()` is true when:
   - the servo module is up,
   - mode is not Bottango,
   - no free-move limit capture is active,
   - and no calibration is running.

   `Manual_Operation::step()` takes a consistent copy of the gamepad, then:
   - **`controlTreads()`**. Left stick: mixes turn and forward into left and right wheel speeds, scaled by `TREAD_MAX_SPEED`, and sends `writeWheelAt` only when the values change. Right stick: computes waist pivot offsets around mid position (511) and calls `setJointTarget` for the front-left and front-right joints.
   - **`controlArms()`**. R1 and L1 extend or retract each arm. R2 and L2 set the shoulder offset. The d-pad nudges rotation. `stepArm()` runs a small state machine per arm. Extension also moves the shoulder in the opposite direction. Retraction rotates home first, waits `ARM_RETRACT_ROTATE_MS`, then pulls the extension and shoulder in. All of it goes through `setJointTarget`.
4. **`sendTargets()`** takes the mutex and snapshots the dirty bitmask, targets, limits and speeds. For each dirty joint it clamps the target to the joint limits and calls `servo->writePositionAt()`. That adds the calibration offset and writes to the bus under the bus lock.

### Servo task and shared bus

Every 20 ms the servo task:
- Runs `stepCalibration()`, which advances the calibration state machine one step per call.
- Skips polling if Bottango has paused it.
- Calls `getFeedBack()` for each found servo.
- Feeds the watchdog between servos, because a silent servo costs the library's IO timeout.

Locking order is always module mutex, then SPI, then I²C, and the servo bus lock is separate. That order is documented in `Universal_Module.h`.

### Peripheral task details

- **Battery** pulls current and voltage from the Current module through its locked accessors (`get_sys_voltage_mV()` and so on) and does not touch the INA232 itself.
- Other tasks read a module through its own public typed functions, reached from the HAL's typed accessors (`robot.imu()`, `robot.battery()`, `robot.current()`, ...). Accessors that only return values cached by `update()` take just the module's own lock, so UI reads don't wait on the bus. Accessors that talk to the hardware (SD space, cap-touch key settings, display brightness) also take the bus lock.

---

## Phase 4: mode switching (CLI to Bottango)

The Bottango app takes over the USB serial port, which the CLI also uses.

**Entering Bottango mode** (`HAL_Robot_Module::set_mode`, line 310):
1. `cli->pause(true)` mutes the CLI. It drops any half-typed line and stops reading and writing the port.
2. The caller waits 2 CLI periods so the CLI task sees the flag.
3. `bottango->requestActive(true)` sets a flag, and the Bottango task acts on it on its next pass.
4. In `Bottango_Module::update()`, `start()` initializes the driver with the servo module:
   - On first use it calls `BottangoCore::bottangoSetup()`.
   - On later uses it calls `initUSBSerialComms()` to re-announce on the port.
5. While running, every 1 ms it calls `BottangoCore::bottangoLoop()`.
6. It leaves Bottango mode when any of these happens:
   - The app sends "stop".
   - No handshake completes within 120 s.
   - The user requests CLI mode again.
7. `leave()` then:
   - Tears down the effectors.
   - Clears the handshake flag.
   - Calls `s_bottangoStopped`, which restores CLI mode and un-pauses it.

While Bottango is active, `controlAllowed()` is false, so the robot task stops sending joint targets.

---

## Phase 5: the calibration and limit-capture flows

Both run in cooperation with the servo and UI tasks.

**Servo calibration** (the `CalState` machine in `Servo_Module`):
1. `calibrationStart()` sets `Warning` and waits for the user to continue.
2. `Countdown` runs for 3 s, and abort is still possible.
3. `Moving` sends each SC servo slowly to the reference pose (511), one servo per update.
4. `Settling` waits up to 25 s for the servos to arrive.
5. `Releasing` turns torque off, one servo per update.
6. `Released` waits for the user to set the horns by hand and confirm.
7. `Finishing` turns torque back on, reads positions, and saves `calibration = read − 511` to NVS.
8. `Done` or `Failed` follows. `calibrationReset()` then returns it to Idle.

**Limit capture** (in `Robot_Protocol`):
1. `limitCaptureBegin()` sets `_freeMove`, which stops the robot task from sending targets.
2. It turns torque off on all SC servos, so you move them by hand.
3. `limitCapture(slot, isMax)` reads the raw position, subtracts calibration, and stores it as a pending min or max.
4. `limitCaptureEnd(save)` does the following:
   - Holds each joint where it was left.
   - Turns torque back on.
   - Optionally commits the limits.
   - Pushes the limits to the servo module.
   - Saves them to NVS.
   - Clears `_freeMove`.

---

## Watchdog and safety

- The peripheral task's TWDT timeout is 2000 ms, and it applies system-wide. A hung bus transaction trips it.
- Every task feeds the watchdog once per pass.
- The servo module also feeds it between servos.
- Joint limits are enforced in `Servo_Module`, so Bottango, CLI and UI writes are all clamped, not just the robot task's.

---

## Summary

Static constructors build the objects. `setup()` initializes the hardware and modules, loads the saved calibration and limits, and starts about 6 FreeRTOS tasks: peripherals, CLI, display touch, servo bus, Bottango, robot control and UI. `loop()` just sleeps. After that, the tasks cooperate through per-module recursive mutexes, shared bus locks, a touch queue, the gamepad state in `Manual_Operation`, and ownership flags (`_mode`, `_freeMove`, calibration state) that decide who may drive the servos.

## Interfaces, manual operation, animations

- `src/ZSPR_Robot_01/interfaces/` holds the abstract interfaces (`-Isrc/ZSPR_Robot_01/interfaces`, included by bare name): `Calibration_Interface.h` (CLI -> calibration), `Joint_Interface.h` (`Manual_Operation` -> `setJointTarget`) and `Animation_Interface.h` (UI -> animation playback). `Robot_Protocol` implements all three.
- `Manual_Operation` (`ZSPR_Robot_01/Manual_Operation.*`) owns the gamepad state and the tread, pivot and arm logic that used to be in `Robot_Protocol`. The **Controller** app (`UI/apps/Controller_App.*`) writes it from an Xbox-style touch layout (`UI_Joystick`, `UI_Trigger`, buttons).
- Animations are the Bottango export in `ZSPR_Robot_01/animations/AnimationCommands_animations.h`. A loop section is played after the commands only when `animationPlay(i, true)`; the UI plays once. The **Animations** app (`UI/apps/Animations_App.*`) lists them in a `UI_ScrollList` (5 rows visible, `ANIM_LIST_VISIBLE_ROWS`, drag to scroll) with a Run / Stop button per row.
- Motor identifier in a curve row = the servo's default bus ID (`SERVO_SLOT_ID`), as with the Bottango driver.
