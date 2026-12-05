# ZSPR-01 architecture

Built from the repo contents on 2026-12-05 (schematics, netlists, firmware headers). Items marked *inferred*
come from part names, sheet names or BOMs and have not been confirmed against the physical robot.

## Board connections

```mermaid
flowchart TB
  subgraph BRAIN["Brain controller (one of)"]
    P4B["p4-brain<br/>ESP32-P4 + audio codec"]
    CM5B["cm5-brain<br/>Raspberry Pi CM5, M.2, camera ports"]
    DBG["debug-brain<br/>bench stand-in"]
  end
  BRAIN -- "J2 to U10, 36-pin A/B: 5V, 3V3, USB, 2 D-PHY data lanes + clock, reset, boot, I2C, power control" --> PRI["primary-controller-p4 (new) or primary-controller-s3 (current firmware)"]
  PRI -- "J1, 2x06 mirrored: UART, BATT, charge power" --> BAT["battery-monitor<br/>STM32C071 + BQ25883 + INA232"]
  PRI -- "J3 SPOX: GND, Motor_PWR, DATA" --> SB["servo-bus<br/>12 x 3-pin ports"]
  SB --> SRV["SC09 bus servos"]
  PRI -- "J6: charge in, GND" --- CHG["charge-board<br/>pogo contacts + ToF"]
  PRI -- "J10: 3V3, SDA, SCL (crossed vs charge board J3)" --- CHG
  CHG -. "J2 magnetic pogo" .- DOCK(["dock"])
```

Pin-level detail for every arrow is in `system/interconnect.yaml`.

## Power path (from sheet and part names; *inferred*)

1. Battery pack (BT1) sits on `battery-monitor`. A BQ25883 charger and a TPS565247 buck are on that board,
   plus an INA232 current monitor. It delivers `VOUT` which arrives on the Primary as `+BATT` (J1 pins 4, 6, 8, 10).
2. Charging: the Charge Board's pogo contacts (J2, VCC/GND) feed `Charge_in` on the Primary (J6). The Primary's
   `charge_regulator` sheet (pins VIN, VOUT, CHARGE_EN, CHARGE_DETECT) produces `CHARGE_PWR`, which goes to the
   battery board's `VIN` (J1 pin 2).
3. The Primary's `power` sheet has two TPS565247 buck converters (U20, U21) and creates `+5V` / `+3.3V` for the
   board. `SYS_5V` and `3.3V` go out to the brain board over the edge connector.
4. Servo power is the separate `Motor_PWR` net on J3 pin 2. It passes Q2 on the Primary. `MOTOR_PWR_EN` (J1 pin 12)
   is probably its enable (confirm).
5. Two INA232 monitors on the Primary measure the system and motor rails. The firmware reports both to the host and
   forwards them to the battery board (`SEND_CURRENT_POWER`).

## Primary controller sheets (primary-controller-p4)

`esp` (ESP32-P4, microSD, programming headers) -> `dsi_module` (ICN6211 DSI-to-RGB bridge driving a 40-pin 2.8in LCD)
and `csi_module` (24-pin OV5647 camera connector) -> `power` -> `charge_regulator` -> `board_io` (IMU, magnetometer,
barometer, ToF VL53L8CX, cap-touch, level shifters, 2 x KTS1622 I/O expanders) -> `audio_module`
(TLV320AIC3104 codec + TPA2012D2 amp).

## Firmware map

| Firmware | Runs on | State |
|---|---|---|
| `fw-primary` (PlatformIO, ESP32-S3) | `primary-controller-s3` | Working code base. FreeRTOS tasks, CLI, host protocol, SC servo bus, Bottango, UI |
| `fw-p4-test` (PlatformIO, ESP32-P4) | `primary-controller-p4` | Bring-up only: display, face animation, ZGFX |
| `fw-battery` (STM32CubeMX + CMake) | `battery-monitor` | BQ25883 charger, INA232, OLED, buttons, UART link |

The brain boards presumably run the host side (Raspberry Pi CM5, or the P4 brain's own ESP32-P4; *inferred*, since `protocol.h` describes the host as a Raspberry Pi). Their software is not in this repo.

## Who talks to whom

| From | To | Over | Protocol |
|---|---|---|---|
| Brain | Primary | USB (`DEV_USB_P/N`, edge connector A5/A6) | `HostProtocol` binary frames + CLI text on USB-CDC |
| Primary | Servos | half-duplex UART at 1 Mbaud via `servo-bus` | SCServo (Feetech-style SC/SMS_STS) |
| Primary | Battery board | UART via J1 | 0x7E framed, CRC8 (see `protocols.md`) |
| PC | Primary | USB | Bottango animation driver (customised for the bus servos) |
| Brain | Primary | `DEV_NRST`, `DEV_BOOT` | reset and boot-mode control of the Primary ESP32 |

## Mechanical (`cad/`)

`cad/STL Models/` holds the printable parts (arm, ear, foot, track, screen mount, battery case, covers) and
`ZSPR_01_Print_Layout.3mf` the print layout. Board outlines (STEP) live with each board in `boards/<id>/hardware/`.
Not yet linked to boards or to `system/boards.yaml`.
