#!/usr/bin/env python3
"""Create signed OTA metadata for an ESP application binary (not merged flash image)."""

import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

REPO = "voltex-at/Dashboard-"
SLOT_SIZE = 0x300000
VERSION = re.compile(r"(?:0|[1-9][0-9]{0,4})\.(?:0|[1-9][0-9]{0,4})\.(?:0|[1-9][0-9]{0,4})")
BOARD = re.compile(r"[a-zA-Z0-9_.-]{1,63}")


def canonical(manifest):
    return (
        f"schema=1\nrepo={REPO}\nversion={manifest['version']}\n"
        f"board={manifest['board']}\nsize={manifest['size']}\n"
        f"sha256={manifest['sha256']}\nurl={manifest['url']}\n"
    ).encode("ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="numeric stable version e.g. 0.1.1")
    parser.add_argument("--board", required=True, help="exact compiled hardware ID")
    parser.add_argument("--firmware", required=True, type=Path)
    parser.add_argument("--signing-key", required=True, type=Path, help="private EC PEM; keep outside repo")
    parser.add_argument("--output", type=Path, default=Path("ota.json"))
    args = parser.parse_args()
    if not VERSION.fullmatch(args.version):
        parser.error("version must be stable numeric X.Y.Z (no v prefix)")
    if not BOARD.fullmatch(args.board):
        parser.error("invalid board ID")
    image = args.firmware.read_bytes()
    if (len(image)<288 or image[0]!=0xe9 or len(image)>SLOT_SIZE or
        image[12:14]!=bytes([9,0]) or image[32:36]!=bytes.fromhex("3254cdab") or
        image[23]!=1 or hashlib.sha256(image[:-32]).digest()!=image[-32:] or
        ("Dashboardy "+args.version+" | Velocity").encode() not in image or
        args.board!="waveshare_s3_lcd35_v2" or args.board.encode()+b"\0" not in image):
        parser.error("not a compatible ESP application image or exceeds the OTA slot")
    manifest = {
        "schema": 1,
        "version": args.version,
        "board": args.board,
        "size": len(image),
        "sha256": hashlib.sha256(image).hexdigest(),
        "url": f"https://github.com/{REPO}/releases/download/v{args.version}/firmware.bin",
    }
    # Derive a public key and ensure this is an EC release signing key.
    # The corresponding immutable public key is provisioned in the firmware.
    pub = subprocess.check_output(
        ["openssl", "ec", "-in", str(args.signing_key), "-pubout"], stderr=subprocess.DEVNULL
    )
    if b"BEGIN PUBLIC KEY" not in pub or pub.strip() not in image:
        parser.error("expected the EC signing key matching the firmware trust anchor")
    signature = subprocess.check_output(
        ["openssl", "dgst", "-sha256", "-sign", str(args.signing_key)],
        input=canonical(manifest),
    )
    manifest["signature"] = base64.b64encode(signature).decode("ascii")
    # Verify the generated signature before emitting metadata.
    with tempfile.TemporaryDirectory() as tmp:
        pubpath, sigpath = Path(tmp) / "public.pem", Path(tmp) / "signature.der"
        pubpath.write_bytes(pub)
        sigpath.write_bytes(signature)
        subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(pubpath),
                        "-signature", str(sigpath)], input=canonical(manifest), check=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary = args.output.with_suffix(args.output.suffix + ".tmp")
    temporary.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    temporary.replace(args.output)


if __name__ == "__main__":
    main()
