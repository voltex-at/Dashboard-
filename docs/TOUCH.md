# Waveshare 3.5 rev 2 — touch hotfix (0.2.2 DEV)

The factory Waveshare example uses an FT6x36-compatible controller on I2C
address 0x38, SDA GPIO8/SCL GPIO7. It reads a 16-byte block starting at
register 0x00, using STOP between the register address and data read. We
now match that behavior, use the factory Arduino default 100 kHz shared
bus, and probe vendor/chip/firmware. A failed touchscreen probe does not
prevent the LCD or serial interface from running.

Reference:
- https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.5/blob/main/examples/arduino/examples/11_lvgl_arduino_v8/11_lvgl_arduino_v8.ino
- https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.5/blob/main/examples/arduino/libraries/SensorLib/src/TouchDrvFT6X36.hpp
- https://github.com/moononournation/Arduino_GFX/blob/v1.5.5/src/display/Arduino_ST7796.cpp

## Bench test (USB, 115200 baud)
1. Flash the matching USB build only, after backing up. Do not erase NVS unnecessarily.
2. Log should contain `TOUCH probe I2C=0x38 ... frame=OK map=0`.
3. Send `touch status`, `touch trace on`. Touch each corner, then the gear.
   Raw and mapped coordinates are printed on press/while holding. Release the
   finger between touches. If no raw events or I2C errors accumulate, report
   the serial output rather than guessing orientation.
4. `demo on` enables clearly marked synthetic data and permits the gear in
   bench tests. A connected scooter with unknown or nonzero speed deliberately
   blocks the settings menu. Turn DEMO off before using the dashboard.
5. The expected landscape corner points are (0,0), (479,0), (479,319), (0,319).
   If a point is mirrored or reversed, `touch map 0..7` selects an explicit
   transform, saved to NVS. Mode 0 is the candidate for ST7796 rotation 1,
   mode 3 is the previous 0.2.1 transform. Modes 4–7 expect landscape raw
   coordinates. Do not cycle modes while riding.
6. Send `touch trace off` and `demo off` after testing.
   `touch reinit` reruns the ID/frame probe without changing the LCD.

Test coverage: pure FT6x36 decoder, valid/invalid status, release, all eight
map bounds, native LVGL settings button test. Hardware I2C ACKs, touch
coordinate direction and tap behavior must still be confirmed on the board.
