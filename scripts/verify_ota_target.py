"""Check the trust embedded into the ESP32-S3 application. No private key required."""
from pathlib import Path
import hashlib, re, ssl, socket, sys
app=Path('.pio/build/waveshare_s3_lcd35_v2/firmware.bin').read_bytes()
assert len(app)<=0x300000 and app[12:14]==b'\x09\0' and app[32:36]==bytes.fromhex('3254cdab')
assert app[-32:]==hashlib.sha256(app[:-32]).digest()
assert not re.search(rb'-----BEGIN [A-Z ]*PRIVATE KEY-----\s+[a-zA-Z0-9+/=]{16,}', app)
assert b'https://github.com/voltex-at/Dashboard-/releases/latest/download/ota.json\0' in app
assert b'waveshare_s3_lcd35_v2\0' in app
def pem(name):
    t=name.encode()
    return re.findall(b'-----BEGIN '+t+b'-----[A-Za-z0-9+=/\\r\\n]+-----END '+t+b'-----',app)
pub=pem('PUBLIC KEY')
assert len(pub)==1
source=Path('include/ota_public.h').read_bytes()
assert pub[0] in source, 'Unexpected signing key. Do not rotate without a transition.'
certs=pem('CERTIFICATE')
assert certs
ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
ctx.load_verify_locations(cadata=b'\n'.join(certs).decode('ascii'))
ctx.maximum_version=ssl.TLSVersion.TLSv1_2
print('OTA firmware and public trust verified, CA count:',len(certs))
if '--network' in sys.argv:
    for host in ('github.com','release-assets.githubusercontent.com'):
        with socket.create_connection((host,443), timeout=12) as sock:
            with ctx.wrap_socket(sock,server_hostname=host) as s:
                print(host, s.version(), 'certificate accepted')
