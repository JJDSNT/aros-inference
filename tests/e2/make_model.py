"""Write the original three-node synthetic LIF fixture in E2 wire format."""
from pathlib import Path
import struct
import sys

payload = bytearray(b"LIFM\x01\0\0\0")
payload += struct.pack("<7I6d", 1, 2, 1, 3, 1, 3, 2, 0, .99, .5, 4., -.05, .08)
payload += struct.pack("<I3d", 0, 1., .25, .125)
payload += struct.pack("<6d", 0, .5, 0, 0, .5, 0)
payload += struct.pack("<4I", 0, 1, 2, 3)
for edge in ((0, 0, 2, .5), (1, 65535, 2, 0), (0, 65535, -1, 0)):
    payload += struct.pack("<2I2d", *edge)
payload += struct.pack("<Id", 0, 1)
payload += struct.pack("<6I", 0, 1, 2, 1, 1, 1)
Path(sys.argv[1]).write_bytes(payload)
