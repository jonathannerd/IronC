"""Exhaustively compare 65,536 input pairs against independent integer semantics."""
import sys
import struct
import subprocess
import tempfile
from pathlib import Path

cc = Path(sys.argv[1]).resolve()
src = Path(__file__).with_suffix(".c").resolve()
def model(x, y):
    v = (x ^ y) + 133
    for _ in range(2):
        v = v * 31 + (17*y + x)
        v = v * 31 + (17*x + y)
    return ((v ^ (y * 13)) + y * 3328) & 0xffffffff

expected = [model(x,y) for x in range(256) for y in range(256)]
with tempfile.TemporaryDirectory() as tmp:
    for flag in ("-O0", "-O1"):
        exe = Path(tmp)/flag
        args = [cc, "-fintegrated-as", "--verify-each", flag, src, "-o", exe]
        result = subprocess.run(args, capture_output=True, timeout=30, check=True)
        assert not result.stderr and not result.stdout
        output = subprocess.run([exe], capture_output=True, timeout=10, check=True)
        assert not output.stderr
        values = struct.unpack("<65536I", output.stdout)
        for k, (obs, want) in enumerate(zip(values, expected)):
            if obs != want:
                raise AssertionError((flag, k//256, k%256, obs, want))
        print(flag, len(expected), "input pairs matched")
