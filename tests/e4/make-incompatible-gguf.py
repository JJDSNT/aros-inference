"""Generate a GGUF descriptor for retired Q4_2, with no trained weights."""
import struct
import sys
from pathlib import Path

header = struct.pack("<4sIQQ", b"GGUF", 3, 1, 0)
name = b"weight"
tensor = struct.pack("<Q", len(name)) + name + struct.pack("<IQIQ", 1, 16, 4, 0)
Path(sys.argv[1]).write_bytes((header + tensor).ljust(64, b"\0") + bytes(32))
