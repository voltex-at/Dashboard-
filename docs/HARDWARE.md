# Board: Waveshare ESP32-S3-Touch-LCD-3.5 rev 2.0
Vendor confirms V1 and V2 share program compatibility, 16 MB flash / 8 MB octal PSRAM, SPI ST7796 and I2C FT6336: https://docs.waveshare.com/ESP32-S3-Touch-LCD-3.5
Pin reference: https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-3.5 ; https://github.com/moononournation/Arduino_GFX/discussions/782 ; https://lcdwizard.com/boards/waveshare-s3-touch-lcd-35
LCD SCK 5, MOSI 1, MISO 2, DC 3, no MCU chip-select, backlight 6; reset via TCA9554 P1 at 0x20. Shared I2C SDA 8/SCL 7, touch 0x38. Driver defaults to 40 MHz and landscape rotation 1. Confirm on bench; color order and touch orientation must be tested in both corners. Do not reassign any other expander outputs or PMIC rails until checked against exact schematics.
