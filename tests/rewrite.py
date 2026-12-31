"""Exhaustively compare 65,536 input pairs against independent integer semantics."""
import sys
import struct
import subprocess
import tempfile
from pathlib import Path

cc = Path(sys.argv[1]).resolve()
src = Path(__file__).with_suffix(".c").resolve()
def fold(x, y):
    v = (x ^ y) + 133
    for _ in range(2):
        v = v * 31 + (17*y + x)
        v = v * 31 + (17*x + y)
    return ((v ^ (y * 13)) + y * 3328) & 0xffffffff

def model(x,y):
    a = fold(x,y) << 32 | fold(y,x)
    b = fold(x^170,y) << 32 | fold(y,x^85)
    q, r = divmod(a,1<<63)
    v = (q + r) ^ (a//256) ^ (b%256) ^ (32*a)
    v ^= ((a & 0xffffffff)//(1<<31)) ^ ((b & 0xffffffff)%(1<<31))
    s,t=x-128,y-128
    signed = int(s/8) + (t - int(t/16)*16) + s*64
    return (v^signed) & ((1<<64)-1)

expected = [model(x,y) for x in range(256) for y in range(256)]
ir = subprocess.run([cc, "-O1", "--verify-each", "--emit-ir", src],
                    capture_output=True, timeout=15, check=True)
assert not ir.stderr
assert all(op in ir.stdout for op in (b"shr.u64", b"shr.u32", b"&.u64", b"shl.u64", b"sdiv_pow2.i64", b"srem_pow2.i64"))
assert b"/.i" not in ir.stdout and b"%.i" not in ir.stdout
assert b"/.u" not in ir.stdout and b"%.u" not in ir.stdout
with tempfile.TemporaryDirectory() as tmp:
    for flag in ("-O0", "-O1"):
        exe = Path(tmp)/flag
        args = [cc, "-fintegrated-as", "--verify-each", flag, src, "-o", exe]
        result = subprocess.run(args, capture_output=True, timeout=30, check=True)
        assert not result.stderr and not result.stdout
        output = subprocess.run([exe], capture_output=True, timeout=10, check=True)
        assert not output.stderr
        values = struct.unpack("<65536Q", output.stdout)
        for k, (obs, want) in enumerate(zip(values, expected)):
            if obs != want:
                raise AssertionError((flag, k//256, k%256, obs, want))
        print(flag, len(expected), "input pairs matched")
