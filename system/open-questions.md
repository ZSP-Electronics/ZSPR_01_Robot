# Open questions and review findings

Found while building `system/` on 2026-12-05. "Evidence" says where each finding comes from. Nothing here was
checked on physical hardware. Items marked WARN also show up when you run `scripts/check_interconnect.py`.
Tell Claude when one is resolved and it will update the YAML and delete the entry.

## Wiring findings (worth a real look first)

1. **Battery link mating is mirrored (J1 <-> J3, 2x06).** Primary J1 pin p meets battery J3 pin 13-p. The pin tables
   only make sense that way (UART TX/RX, GND/GND, +BATT/VOUT all line up). A straight 1:1 mating would put
   Primary GND on battery VOUT. Confirm the physical orientation of the socket versus the header.
   Evidence: both pin tables, `interconnect.yaml` link `battery-link`.
2. **Charge Board I2C is crossed (WARN).** Primary J10: pin 2 = SDA, pin 3 = SCL. Charge Board J3: pin 2 = SCL,
   pin 3 = SDA. A straight JST PH cable swaps SDA and SCL. Either the cable is crossed or a connector needs fixing.
   Evidence: `board_io.kicad_sch` J10, Charge Board `production/netlist.ipc`.
3. **`MOTOR_PWR_EN` goes nowhere on the battery board (WARN).** Primary J1 pin 12 maps to battery J3 pin 1, which
   has no net (netlist shows a lone `NET-(J3-PIN_1)`). Is `MOTOR_PWR_EN` meant to be wired on the battery board,
   or is it only an output used on the Primary?
4. **SPI pins on the brain connector are unconnected (WARN).** Primary U10 B7-B10 carry `SYS_SPI_MOSI/CLK/CS/MISO`,
   but pins b7-b10 on `p4-brain`, `cm5-brain` and `debug-brain` J2 have no net. Intentional (reserved) or missing?
5. **Debug Brain FFC pin 1 (WARN).** Primary-S3 J4 pin 1 is 3V3; Debug Brain J3 pin 1 has no net. Also the lane at pins
   7/8 is named `DPHY0_C_*` on the Primary and `ex0_d3_*` on the Debug Brain. Confirm that is the clock lane.
6. **Which connectors on the Servo Bus board are inputs?** Assumed J11/J12 (vertical SPOX) are the inputs from
   the Primary and J1-J10 are servo ports. All twelve are wired identically, so the data does not say.

## Repo and tooling

7. **No KiCad source in the repo for seven boards** (2026-12-05 update): `primary-controller-s3`, `charge-board`, `servo-bus`
   (only PDF/STEP/BOM/production exports, so checks use IPC netlists, connector pins only) and `primary-controller-p4`, `p4-brain`,
   `cm5-brain`, `debug-brain` (their hardware/ folders are empty or missing after the reorganisation). `battery-monitor` now has source.
   Where are those projects, and should they be added so ERC and reviews work for them?
8. **`Debug Brain Controller` was in `.gitignore`** in the earlier tree. The current `.gitignore` has only old PlatformIO/STM32 paths (`/firmware/...`), which no longer match anything: update them to `boards/*/firmware/**/.pio/` etc. when you want.
9. **Primary P4 PCB looked older than its schematic** (earlier tree; the files are not in the repo now). By file timestamps the `.kicad_pcb` was last saved
   2026-09-20, the schematic and sub-sheets 2026-12-05. Open the PCB and run "Update PCB from Schematic" if that is real.
10. **Generated KiCad files are probably cluttering the repo.** `*-backups/` zips, `fp-info-cache` (about 4 MB per board),
    `_autosave-*`, `*.kicad_sch-bak`, `*.kicad_prl`, and `boards/battery-monitor/firmware/.venv` and `.settings` (that firmware is not in the repo yet).
    I could not run git here, so I do not know which are tracked. If they are, a `.gitignore` addition like this helps
    (not applied, your `.gitignore` is untouched):
    ```
    **/*-backups/
    **/fp-info-cache
    **/_autosave-*
    **/*.kicad_sch-bak
    **/*.kicad_prl
    boards/*/firmware/.venv/
    boards/*/firmware/.settings/
    boards/*/firmware/.pio/
    boards/*/firmware/build/
    ```
11. **Duplicated libraries.** `Display`, `Robot_Face` and `ZGFX` exist as identical copies in `fw-primary` and `fw-p4-test`
    (same file sizes). A shared folder (for example `libs/firmware/`) would stop them drifting apart.

## Firmware vs hardware

12. **No firmware for the P4 Primary yet.** `fw-primary` pin maps (`hardware_config.h`: RGB panel, I2C 8/18, motor UART 43/44,
    battery UART 1/2) describe the S3 board. `fw-p4-test` has no pin map.
13. **Battery UART baud rate and the Primary-side implementation** were not found in the files read (see `protocols.md`).
    The code comment says the link is "not yet validated against real hardware".
14. **EXECUTION_FLOW.md** says it was written from a read of the source and not built or run, so timings in it are unverified.

## Not done yet (possible next steps)

* Run `python scripts/export_all.py` on your Windows machine so each `boards/<id>/hardware/exports/` holds real kicad-cli netlists and ERC
  reports. After that `check_interconnect.py` uses those instead of the rough tracer.
* Add a script that checks each firmware pin map against the board's `connectors.json` / netlist.
* Fill in the pin-level tables for the remaining connectors (display, camera, microSD, headers) in `interconnect.yaml` or a
  per-board `pins.md`.
