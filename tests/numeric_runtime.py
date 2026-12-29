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

# The end pointer is part of each conversion, including malformed exponents.
strings = ["", "   +.", "0x", "0x.p2", ".0!", "-0.0", "  12.75tail", "2e+", "0x1.fp-",
           "0x.4P+2zzz", "0x1f ", "0.125e002", "+INFINITYx", "-inf", "1e99999", "1e-99999",
           "1.000000059604644775390626", "1.0000000000000000000542101086242752217003726400434971",
           "0x1p-149", "0x1p-1074", "0x1p-16445", "0x1.fffffffffffffffep+16383"]
strings += [f"{rng.randrange(1,10**35)}e{rng.randint(-355,274)}end" for _ in range(32)]
strings += [f"-0x1.{rng.getrandbits(80):020x}p{rng.randrange(-16000,16000)}#" for _ in range(32)]
driver = """#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
static const char *inputs[]={""" + ",".join('"'+x+'"' for x in strings) + """};
int main(void) {
    char *p;
    for (int j=0;j<sizeof(inputs)/sizeof(inputs[0]);j++) {
        const char *s=inputs[j];
        float f=strtof(s,&p);
        fwrite(&f,1,4,stdout);
        putchar(p-s);
        double d=strtod(s,&p);
        fwrite(&d,1,8,stdout);
        putchar(p-s);
        long double l=strtold(s,&p);
        fwrite(&l,1,10,stdout);
        putchar(p-s);
    }
    double v=strtod("NaN(payload)end",&p);
    if(v==v || *p!='e') return 1;
    errno=0;
    v=strtod("1e-99999",&p);
    if(v!=0 || *p || errno!=ERANGE) return 2;
    errno=0;
    v=strtod("1e99999",&p);
    if(v<1e308 || *p || errno!=ERANGE) return 3;
    return 0;
}"""
with tempfile.TemporaryDirectory(dir=build) as tmp:
    work = Path(tmp)
    unit, exe = work/"strings.c", work/"check"
    unit.write_text(driver)
    assert not run(ref, "-std=c17", "-fno-builtin", unit, "-o", exe)
    expected = run(exe)
    assert len(expected)==25*len(strings)
    for level in ("-O0","-O1"):
        assert not run(candidate, level, "--verify-each", "-fintegrated-as",
                       "--linux-static", "--ld="+str(build/"iron-ld"),
                       unit, root/"runtime/convert.c", build/"libiron.a", "-o", exe)
        actual = run(*prefix,exe)
        assert len(actual)==len(expected)
        for j,s in enumerate(strings):
            got, want = [buf[j*25:(j+1)*25] for buf in (actual,expected)]
            assert got==want,(level, s, got.hex(), want.hex())
        print(level,3*len(strings),"strtof, strtod, strtold encodings and end positions matched")
