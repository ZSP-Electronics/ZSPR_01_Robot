# Protocols between boards and to the host

Sources: `boards/primary-controller-s3/firmware/ZSPR_01_Primary_Controller/lib/HostProtocol/protocol.h`,
`boards/battery-monitor/firmware/Libraries/Comms/Battery_Link.h`, `include/hardware_config.h`,
`src/peripheral_config.h`. Only the headers were read; implementations were not reviewed or run.
When a protocol changes, both ends change in the same commit.

All frames use CRC-8 Dallas/Maxim (poly 0x31, init 0x00).

## 1. Battery link: Primary <-> Battery Monitor (UART over J1)

Wire: Primary `IN_TX` (J1 pin 11) -> battery `UART_RX`; battery `UART_TX` -> Primary `IN_RX` (J1 pin 1).
Battery side uses USART1 (`Serial`), nothing else shares the port. Baud rate: **not found in the headers read, fill in**.
Primary side: enabled by `ENABLE_BATTERY`; `peripheral_config.h` calls it the "Serial2 link". The likely S3 pins are
`BOARD_SERIAL_TX = 1`, `BOARD_SERIAL_RX = 2`, but the pin-to-link mapping was not confirmed in the code.
The code comment says the link is "not yet validated against real hardware".

```
[0] SOF 0x7E   [1] CMD   [2] LEN (0..32)   [3..3+LEN-1] DATA   [3+LEN] CRC8 over CMD, LEN, DATA
```

| CMD | Name | Direction | Data |
|---|---|---|---|
| 0x00 | PING | Primary -> Battery | none. Reply: ASCII "OK" |
| 0x01 | SEND_CURRENT_POWER | Primary -> Battery | 12 bytes: sysBus_mV u16, sysCurrent_mA s16, sysPower_mW u16, motorBus_mV u16, motorCurrent_mA s16, motorPower_mW u16 (little endian) |
| 0x02 | REQUEST_VOLTAGE | Primary -> Battery | none. Reply: battery voltage mV, u16 LE |

Implementations: battery side `Battery_Link.h`. Primary side `Battery_Module` (referenced by the firmware
docs and the `-Isrc/ZSPR_Robot_01/modules` include path; not reviewed).

## 2. Host link: Brain/PC <-> Primary (USB-CDC)

Same USB-CDC port as the human CLI. Binary frames are told apart from CLI text by the sync bytes.

```
[0] 0xAA  [1] 0x55  [2] LEN (0..200)  [3] CMD  [4..4+LEN-1] PAYLOAD  [4+LEN] CRC8 over LEN, CMD, PAYLOAD
```

Responses: first payload byte is a status (0 OK, 1 unknown cmd, 2 bad args, 3 peripheral disabled, 4 hardware fault).

| CMD range | Group |
|---|---|
| 0x00-0x02 | PING, CAPS_QUERY (capability bitmask), EVENT_POST (queue a command for a later tick) |
| 0x10-0x13 | SERVO_SET_POS, SET_SPEED, SET_TORQUE, READ |
| 0x20 | TOF_READ (8x8 zones, u16 mm) |
| 0x30-0x32 | IMU_READ, MAG_READ, COMPASS_HEADING (float32 LE) |
| 0x40-0x41 | CURRENT_READ_SYS / MOTOR |
| 0x50 | TOUCH_READ |
| 0x60-0x63 | SD_LIST, READ, WRITE, DELETE |

Capability bits (`CAPS_QUERY`): servo, ToF, current sense, touch, IMU/compass, SD, display, buzzer, battery.
Full definitions: `protocol.h`. The physical path on the robot is USB `DEV_USB_P/N` on the edge connector (A5/A6).

## 3. Servo bus: Primary <-> SC09 servos (half-duplex UART)

* Primary side: ESP32-S3 `Serial1` at 1 Mbaud, pins `BOARD_MOTOR_TX = 43`, `BOARD_MOTOR_RX = 44` (S3 board).
* Wire: Primary J3 pin 3 `MOTOR_DATA` -> `servo-bus` `DATA` on all 12 ports; pin 2 `Motor_PWR` -> `VCC`; pin 1 GND.
* Library: `lib/SCServo` (local RTOS-safe copy, see `RTOS_PATCHES.md`). Servo slot -> bus id table: `SERVO_SLOT_ID`.
* Servo task polls feedback every 20 ms. Slots 0 and 1 (ST wheel servos) are skipped while `servoOverride` is on.

## 4. Bottango (PC animation software)

Bottango drives the servos over the Primary's USB. `lib/BottangoArduinoDriver` is kept unmodified and
`scripts/zspr_bottango.py` (a PlatformIO pre-script) swaps in the bus-servo class. Patches are listed in
`lib/BottangoArduinoDriver/ZSPR_PATCHES.md`. Mode switching is `HAL_Robot_Module::set_mode()`.

## 5. Brain <-> Primary control lines (edge connector)

`DEV_NRST` (A11) resets the Primary ESP32. `DEV_BOOT` (B11) sets its boot mode. `BRAIN_PWR_DIS` (B13),
`RPI_PWR_BUT` (A8) and `RPI_PWR_SUP_EN` (A9) handle brain power. `DSI_CSI_SDA0/SCL0` (B14/B15) is an I2C bus for
the camera/display. `CAM_GPIO_0/1` (B17/B16) are camera GPIOs. Full list in `interconnect.yaml`.
