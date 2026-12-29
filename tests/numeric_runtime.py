"""Compare libiron in actual Linux executables to the host C library."""
from pathlib import Path
import math
import platform
import random
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
candidate = Path(sys.argv[3]).resolve() if len(sys.argv)>3 else build/"ironc"
prefix = []
if platform.system() != "Linux" or platform.machine() != "x86_64":
    if shutil.which("qemu-x86_64"):
        prefix = ["qemu-x86_64"]
    elif (root/"build/emulator/unicorn").is_dir():
        prefix = [sys.executable, root/"scripts/elf_runner.py", "--large"]
    else:
        sys.exit(77)

def run(*cmd):
    r = subprocess.run(cmd, capture_output=True, timeout=90)
    if r.returncode or r.stderr:
        raise RuntimeError((cmd, r.returncode, r.stderr[:1500]))
    return r.stdout

rng = random.Random(15748)
cases = [(0.0, -3.0), (-0.0, 3.0), (1.0, 0.0), (-7.5, 2.5), (-1.5, -3.0),
         (2.0, -1074.0), (0.5, 1024.0), (5e-324, 2.0), (2.0**-1022, 0.5),
         (2.0**53, 0.5), (1.7976931348623157e308, 1.5), (0.1, -0.3),
         (math.nextafter(1, 2), 1e12), (math.nextafter(1, 0), 1e16)]
cases += [(math.ldexp(rng.uniform(-1, 1), rng.randint(-1050, 1023)),
           rng.uniform(-10, 10)) for _ in range(50)]
cases += [(rng.uniform(0.1, 8), rng.uniform(-30, 30)) for _ in range(64)]
items = ",\n".join("{"+a.hex()+","+b.hex()+"}" for a,b in cases)
ops = ["fabs(x)", "copysign(x,y)", "floor(x)", "ceil(x)", "round(x)", "trunc(x)",
       "modf(x,&whole)", "whole", "frexp(x,&e)", "(double)e", "ldexp(m,e)",
       "ldexp(x,j-65)", "fmod(x,y)", "log(fabs(x))", "log2(fabs(x))", "log10(fabs(x))",
       "exp(y)", "pow(x,y)"]
source = """#include <math.h>
#include <stdio.h>
static double inputs[][2] = {""" + items + """};
static void put(double d) { fwrite(&d, 1, 8, stdout); }
int main(void) {
    for(int j=0;j<sizeof(inputs)/sizeof(inputs[0]);j++) {
        double x=inputs[j][0],y=inputs[j][1],whole;
        int e;
        double m=frexp(x,&e);
""" + "".join(f"put({op});\n" for op in ops) + "}return 0;}"

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work = Path(tmp)
    unit = work/"numeric.c"
    exe = work/"check"
    unit.write_text(source)
    assert not run(ref, "-std=c17", "-fno-builtin", unit, "-lm", "-o", exe)
    expected = run(exe)
    assert len(expected) == len(cases)*len(ops)*8
    for level in ("-O0", "-O1"):
        assert not run(candidate, level, "--verify-each", "-fintegrated-as",
                       "--linux-static", "--ld="+str(build/"iron-ld"),
                       unit, root/"runtime/math.c", build/"libiron.a", "-o", exe)
        actual = run(*prefix, exe)
        assert len(actual)==len(expected)
        worst = 0
        for offset in range(0,len(actual),8):
            j, index = divmod(offset//8, len(ops))
            a, b = [struct.unpack_from("<d", buf, offset)[0] for buf in (actual, expected)]
            if math.isnan(a) and math.isnan(b):
                continue
            error = abs(a-b)/math.ulp(b) if math.isfinite(a) and math.isfinite(b) else 0
            if index >= 13 and b and math.isfinite(b) and math.isfinite(a) and error <= 3:
                worst = max(worst, error)
                continue
            assert actual[offset:offset+8]==expected[offset:offset+8], (level, cases[j], ops[index], a,b)
        print(level,len(actual)//8,"numeric results passed, maximum transcendental error",worst,"ulps")
