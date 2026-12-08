"""Generate a synthetic SNN that exercises the full edge budget every tick."""
from pathlib import Path
import struct
import sys

sensors = neurons = 256
edges = sensors * neurons
payload = bytearray(b"LIFM\x01\0\0\0")
payload += struct.pack("<7I6d", sensors, neurons, 1, 1, 0, edges, 0,
                       0, .99, .5, 4, -.05, .08)
payload += struct.pack("<I3d", 0, 1, 0, 1) * sensors
payload += struct.pack("<3d", 0, .5, 0) * neurons
payload += struct.pack("<" + "I" * (sensors + neurons + 1),
                       *(min(i, sensors) * neurons for i in range(sensors + neurons + 1)))
row = b"".join(struct.pack("<2I2d", target, 65535, 2, 0) for target in range(neurons))
payload += row * sensors
payload += bytes(4 * (sensors + neurons))
payload += struct.pack("<I", sensors + neurons)
Path(sys.argv[1]).write_bytes(payload)
