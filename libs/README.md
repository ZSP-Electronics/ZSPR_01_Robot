# libs

Shared KiCad libraries used by more than one board.

| Library | Contents |
|---|---|
| `ESP32-P4-Core/` | Symbol (`ESP32-P4-Core.kicad_sym`, 2 units) and footprint (`ESP32-P4-Core.pretty/ESP32-P4-Core.kicad_mod`) for the Waveshare ESP32-P4-Core module. Generated from the Waveshare docs; pad size is an assumption, see below |

## ESP32-P4-Core: check before ordering boards

* Pad size (0.8 x 1.5 mm, 0.9 mm under the module, 0.6 mm outside) is an assumption, Waveshare publishes no land pattern.
* Pin electrical types are judgment calls (DSI output, CSI input, `ESP_LDO_VO1-4` passive).
* No 3D model. Waveshare offers `ESP32-P4-CORE_V0.zip` (contents unknown).
* Dimensions come from the 32 MB version's drawing.

## Using a library in KiCad

Add `libs/<name>/<name>.kicad_sym` to the symbol library table and `libs/<name>/<name>.pretty` to the footprint library
table, both with the nickname `<name>` (the symbol's footprint field expects `ESP32-P4-Core:ESP32-P4-Core`). A
project-relative path such as `${KIPRJMOD}/../../../libs/ESP32-P4-Core/...` (from `boards/<id>/hardware/`) keeps the repo portable.
