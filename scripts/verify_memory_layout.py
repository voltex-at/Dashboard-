#!/usr/bin/env python3
"""Verify the ESP32-S3 ELF uses our LVGL pool hook and not a 100 KiB static arena."""
import os
import pathlib
import subprocess
core=pathlib.Path(os.environ.get('PLATFORMIO_CORE_DIR',pathlib.Path.home()/'.platformio'))
nm=core/'packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm'
elf=pathlib.Path('.pio/build/waveshare_s3_lcd35_v2/firmware.elf')
symbols=subprocess.check_output([str(nm),'-S',str(elf)],text=True)
assert 'dashboard_lvgl_pool_alloc' in symbols, 'Device LVGL pool allocator is not linked'
assert 'work_mem_int' not in symbols, 'LVGL static internal pool remains linked'
print('PASS: device LVGL custom pool hook linked; static internal arena absent')
assert any(line.split()[-2:]==['T','verifyRollbackLater'] for line in symbols.splitlines()), 'Missing strong Arduino rollback deferral'
print('PASS: strong C verifyRollbackLater hook in target ELF')
