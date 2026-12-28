#!/usr/bin/env python3
"""Merge the exact Waveshare S3 3.5 rev2 PlatformIO build for first USB installation."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--build", type=Path, default=Path(".pio/build/waveshare_s3_lcd35_v2"))
p.add_argument("--output", type=Path, required=True)
args = p.parse_args()
core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home()/".platformio"))
packages = core/"packages"
esptool = packages/"tool-esptoolpy"/"esptool.py"
app0 = packages/"framework-arduinoespressif32"/"tools"/"partitions"/"boot_app0.bin"
# Offsets match Arduino-ESP32 S3 PlatformIO builder and partitions.csv.
images = [(0x0,args.build/"bootloader.bin"), (0x8000,args.build/"partitions.bin"),
          (0xe000,app0), (0x10000,args.build/"firmware.bin")]
limits = [0x8000,0x6000,0x2000,0x300000]
for (_, image), limit in zip(images,limits):
    if not image.is_file() or image.stat().st_size == 0 or image.stat().st_size > limit:
        p.error(f"Missing, empty or oversized image: {image}")
if not esptool.is_file():
    p.error(f"PlatformIO esptool missing: {esptool}")
args.output.parent.mkdir(parents=True,exist_ok=True)
cmd = [sys.executable,str(esptool),"--chip","esp32s3","merge_bin","-o",str(args.output),
       "--flash_mode","qio","--flash_freq","80m","--flash_size","16MB"]
for address,image in images:
    cmd.extend([hex(address),str(image)])
subprocess.run(cmd,check=True)
