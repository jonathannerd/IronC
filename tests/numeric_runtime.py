"""Compare libiron in actual Linux executables to the host C library."""
from pathlib import Path
from decimal import Decimal, localcontext
import math
import platform
import random
import shutil
import struct
import subprocess
import sys
import tempfile
from root_oracle import root_checks
from scaling_model import scaling_model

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

def angular_errors(actual,expected):
    assert len(actual)==len(expected)==18*18*44
    offset=0
    errors=[0,0,0]
    for j in range(18*18):
        for k,width in enumerate((4,8,10)):
            def rank(data):
                bits=int.from_bytes(data[offset:offset+width],'little')
                sign=bits>>(width*8-1)
                if width==10:
                    bits=(bits>>64)<<63 | (bits&((1<<63)-1))
                return sign,bits
            for op in ('atan2','carg'):
                s,a=rank(actual)
                t,b=rank(expected)
                assert s==t and (a==b if not a or not b else abs(a-b)<=2),(j,width,op,s,t,a,b)
                errors[k]=max(errors[k],abs(a-b))
                offset+=width
    return errors

# Check value bits, excluding the six padding bytes of x87 objects.
def check_formats(name, define):
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        edge = root/'tests'/f'{name}.c'
        exe = Path(tmp)/'reference'
        assert not run(ref,'-std=c17','-fno-builtin',define,edge,'-lm','-o',exe)
        expected = run(exe)
        if name=='scale':
            # Compare the system library independently. The candidate must
            # match every byte from the integer model, even on disagreement.
            oracle = scaling_model()
            mask, system = expected[0], expected[1:]
            assert len(oracle)==len(system)
            offset = differences = 0
            for width,precision in [(4,24),(8,53),(10,64)]:
                size=3*width+8
                for sample in range((precision+10)*12):
                    if system[offset:offset+size]!=oracle[offset:offset+size]:
                        differences+=1
                        print('system scale mismatch, precision',precision,'sample',sample)
                    offset+=size
            print('system extreme exponent mismatch width mask',mask,'scaling differences',differences)
            expected=oracle
        if name=='roots':
            root_checks(expected)
        for level in ('-O0','-O1'):
            flags=[candidate,level,'--verify-each','-fintegrated-as','-DTEST_ERRNO']
            binary64=Path(tmp)/('narrow'+level)
            assert not run(*flags,'-mlong-double-64',edge,root/'runtime/math.c','-o',binary64)
            assert not run(binary64)
            linux=Path(tmp)/(name+level)
            assert not run(*flags,define,'--linux-static','--ld='+str(build/'iron-ld'),
                           edge,root/'runtime/math.c',build/'libiron.a','-o',linux)
            actual=run(*prefix,linux)
            if name=='scale':
                assert len(actual)==len(expected)==66096
                for offset,(a,b) in enumerate(zip(actual,expected)):
                    assert a==b,(level,'scaling byte',offset,a,b)
                print(level,'2052 exponent splits and scalings matched the exact integer model')
            elif name=='roots':
                errors=root_checks(actual,expected)
                print(level,768*3*3,'sqrt, hypot and cabs results, maximum ulps',*errors)
            elif name=='phase':
                errors=angular_errors(actual,expected)
                print(level,18*18*6,'atan2 and carg results, maximum ulps per precision',*errors)
            else:
                assert len(actual)==len(expected)==256*9*(4+8+10)
                for offset,(a,b) in enumerate(zip(actual,expected)):
                    assert a==b,(level,'adjacent sample',offset//198,'byte',offset%198,a,b)
                print(level,256*9*3,'bit-exact results in three formats plus range and binary64 checks')

check_formats('scale','-DDUMP_SCALE')
check_formats('adjacent','-DDUMP_STEPS')
check_formats('roots','-DDUMP_ROOTS')
check_formats('phase','-DDUMP_ANGLES')

rng = random.Random(15748)
cases = [(0.0, -3.0), (-0.0, 3.0), (1.0, 0.0), (-7.5, 2.5), (-1.5, -3.0),
         (2.0, -1074.0), (0.5, 1024.0), (5e-324, 2.0), (2.0**-1022, 0.5),
         (2.0**53, 0.5), (1.7976931348623157e308, 1.5), (0.1, -0.3),
         (math.nextafter(1, 2), 1e12), (math.nextafter(1, 0), 1e16)]
cases += [(math.pi / 2, 1.0), (math.nextafter(math.pi, 4), 2.0),
          (math.nextafter(1.0, 0), 0.5), (-1.0, -0.0), (-0.0, -0.0), (-1e280, -1.5)]
cases += [(math.ldexp(rng.uniform(-1, 1), rng.randint(-1050, 1023)),
           rng.uniform(-10, 10)) for _ in range(50)]
cases += [(rng.uniform(0.1, 8), rng.uniform(-30, 30)) for _ in range(64)]
items = ",\n".join("{"+a.hex()+","+b.hex()+"}" for a,b in cases)
ops = ["fabs(x)", "copysign(x,y)", "floor(x)", "ceil(x)", "round(x)", "trunc(x)",
       "modf(x,&whole)", "whole", "frexp(x,&e)", "(double)e", "ldexp(m,e)",
       "ldexp(x,j-65)", "fmod(x,y)", "sqrt(fabs(x))", "log(fabs(x))", "log2(fabs(x))", "log10(fabs(x))",
       "exp(y)", "pow(x,y)", "sin(x)", "cos(x)", "tan(x)", "atan(x)", "atan2(y,x)",
       "asin(x)", "acos(x)"]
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
            if index >= ops.index("log(fabs(x))") and b and math.isfinite(b) and math.isfinite(a) and error <= 3:
                worst = max(worst, error)
                continue
            assert actual[offset:offset+8]==expected[offset:offset+8], (level, cases[j], ops[index], a,b)
        print(level,len(actual)//8,"numeric results passed, maximum transcendental error",worst,"ulps")

# Around zero the naive exponential difference loses the entire input.
# Probe both adjacent doubles at each algorithm or range boundary.
points = [0.0, 2.0**-1074, 2.0**-1022, 2.0**-54, 2.0**-27, 0.25, 0.5, 1.0,
          2.0, 20.0, 38.0, 2.0**28, 709.782712893384, 710.4758600739439,
          1.7976931348623157e308]
samples = [v for x in points for v in (math.nextafter(x,0), x, math.nextafter(x,math.inf))]
stress = random.Random(17642)
samples.extend(stress.uniform(0,1) for _ in range(96))
samples.extend(stress.uniform(1,711) for _ in range(96))
samples.extend(math.ldexp(stress.random(),stress.randint(-1074,1023)) for _ in range(96))
samples = [y for x in samples for y in (x,-x)]
functions = ('sinh','cosh','tanh','asinh','acosh','atanh','expm1','log1p')
# Independent real-valued formulas at 100 decimal digits. For |x| below
# 2^-70, terms after the leading one round away in every binary64 result.
def decimal_values(x):
    a = abs(x)
    if a < 2.0**-70:
        return (x,1.0,x,x,math.nan,x,x,x)
    with localcontext() as ctx:
        ctx.prec = 100
        z = Decimal.from_float(a)
        odd = lambda value: math.copysign(float(value),x)
        if a > 800:
            sh = ch = math.inf
            th = 1
            em = -1 if x < 0 else math.inf
        else:
            e = z.exp()
            inverse = 1 / e
            sh, ch = (e-inverse)/2, (e+inverse)/2
            th = sh/ch
            em = (inverse if x < 0 else e) - 1
        ash = (z + (z*z+1).sqrt()).ln()
        ach = (z + (z*z-1).sqrt()).ln() if x >= 1 else math.nan
        ath = ((1+z)/(1-z)).ln()/2 if a < 1 else (math.inf if a==1 else math.nan)
        lp = (1+Decimal.from_float(x)).ln() if x >= -1 else math.nan
        return (odd(sh),float(ch),odd(th),odd(ash),float(ach),odd(ath),float(em),float(lp))

precise = b''.join(struct.pack('<8d',*decimal_values(x)) for x in samples)
values = ','.join(x.hex() if math.isfinite(x) else ('-' if x < 0 else '')+'INFINITY' for x in samples)
driver = """#include <math.h>
#include <stdio.h>
static double inputs[]={""" + values + """};
int main(void) {
    for(unsigned i=0;i<sizeof inputs/sizeof *inputs;i++) {
        double x=inputs[i];
        double a[]={""" + ','.join(f'{name}(x)' for name in functions) + """};
        if (fwrite(a,1,sizeof a,stdout)!=sizeof a) return 1;
    }
    return 0;
}"""
with tempfile.TemporaryDirectory(dir=build) as tmp:
    unit,exe = Path(tmp)/'extra.c',Path(tmp)/'extra'
    unit.write_text(driver)
    edge = root/'tests/hyperbolic.c'
    for src in (edge,unit):
        assert not run(ref,'-std=c17','-fno-builtin',src,'-lm','-o',exe)
        expected = run(exe)
        if src == edge:
            assert not expected
    assert len(expected)==8*len(samples)*len(functions)
    for level in ('-O0','-O1'):
        for src in (edge,unit):
            assert not run(candidate,level,'--verify-each','-fintegrated-as','-DTEST_ERRNO',
                           '--linux-static','--ld='+str(build/'iron-ld'),src,root/'runtime/math.c',
                           build/'libiron.a','-o',exe)
            actual=run(*prefix,exe)
            if src == edge:
                assert not actual
        assert len(actual)==len(expected)
        errors = []
        for name,oracle in [('system',expected), ('decimal',precise)]:
            worst = 0
            for offset in range(0,len(actual),8):
                row,col = divmod(offset//8,len(functions))
                a,b = [struct.unpack_from('<d',buf,offset)[0] for buf in (actual,oracle)]
                if math.isnan(a) and math.isnan(b):
                    continue
                info = (level,name,functions[col],samples[row].hex(),a,b)
                if math.isfinite(a) and math.isfinite(b) and a and b:
                    error = abs(a-b)/math.ulp(b)
                    worst=max(worst,error)
                    assert error<=3,(info,error)
                else:
                    assert actual[offset:offset+8]==oracle[offset:offset+8],info
            errors.append(worst)
        print(level,len(actual)//8,'hyperbolic, expm1 and log1p results passed, maximum ulps against system and Decimal',*errors)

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

    # Compare wide values and end positions to both the platform wide
    # functions and the already checked C-locale byte equivalents.
    wide = """#include <wchar.h>
#include <stdio.h>
static const wchar_t *inputs[]={""" + ",".join('L"'+x+'"' for x in strings) + """};
int main(void) {
    wchar_t *p;
    for (int j=0;j<sizeof(inputs)/sizeof(inputs[0]);j++) {
        const wchar_t *s=inputs[j];
        float f=wcstof(s,&p);
        fwrite(&f,1,4,stdout);
        putchar(p-s);
        double d=wcstod(s,&p);
        fwrite(&d,1,8,stdout);
        putchar(p-s);
        long double l=wcstold(s,&p);
        fwrite(&l,1,10,stdout);
        putchar(p-s);
    }
    return 0;
}"""
    unit.write_text(wide)
    assert not run(ref, "-std=c17", "-fno-builtin", unit, "-o", exe)
    host = run(exe)
    assert len(host)==len(expected)
    for j,s in enumerate(strings):
        a, b = [buf[j*25:(j+1)*25] for buf in (host,expected)]
        assert a==b,("reference wide vs narrow",s,a.hex(),b.hex())
    edges = root/"tests/wide_numbers.c"
    assert not run(ref, "-std=c17", "-fno-builtin", edges, "-o", exe)
    assert not run(exe)
    for level in ("-O0","-O1"):
        flags = [candidate, level, "--verify-each", "-fintegrated-as"]
        elf = ["--linux-static", "--ld="+str(build/"iron-ld"), build/"libiron.a"]
        for src, want in [(unit,expected), (edges,b"")]:
            assert not run(*flags, src, "-o", exe)
            assert run(exe)==want
            assert not run(*flags, "-DTEST_ASCII", src, root/"runtime/convert.c",
                           *elf, "-o", exe)
            assert run(*prefix,exe)==want
        print(level,3*len(strings),"wcstof, wcstod, wcstold values and offsets, long tie and wide stops passed")

# Exercise ties, a carry into the next decade, signed zero, the %g style
# threshold after rounding, and hexadecimal precision with alternate form.
nums = [0.0, -0.0, -2.5, 0.5, 3.5, 0.125, -0.0625, 9.999999, 0.0000999999,
        99999.875, 1.0 / 3, 1e-307, 5e-324, -1e-311, 2.225073858507201e-308, 1.7976931348623157e308]
nums += [math.ldexp(rng.uniform(-1,1),rng.randrange(-1040,1024)) for _ in range(24)]
wide = ["0.0L","-0.0L","0.5L","2.5L","1.0L+0x1p-63L","-0.125L","1.0L/3",
        "0x1.fffffffffffffffep80L","0x1p-88L","1.0e90L"]
fmt = """#include <stdio.h>
#include <string.h>
static double values[]={""" + ",".join(x.hex() for x in nums) + """};
static long double wide[]={""" + ",".join(wide) + r"""};
int main(void) {
    for(int j=0;j<sizeof(values)/sizeof(values[0]);j++) {
        double d=values[j];
        printf("%f|%+.0f|%#.3f|% .12E|%022.5e|%g|%#.4G|%.17g|%a|%#018.5A|%.*g\n",
               d,d,d,d,d,d,d,d,d,d,j%20,d);
    }
    for(int j=0;j<sizeof(wide)/sizeof(wide[0]);j++) {
        long double v=wide[j];
        printf("%.21Lg|%.0Lf|%#-.10Le|%+*.*Lf|%d\n",v,v,v,-16,j+1,v,j);
    }
    char b[7];
    int n=snprintf(b, sizeof b, "%08.2f %.4g %.3Le", -1.5, 0.003, 2.0L);
    printf("%s %d\n",b,n);
    printf("%#x %+08d %#.0o %#.5o %hhd %hhu %hd %hu %*s\n",
           42,-11,0,14,255,257,65535,65537,-5,"x");
    return 0;
}"""
with tempfile.TemporaryDirectory(dir=build) as tmp:
    work = Path(tmp)
    unit, exe = work/"render.c", work/"check"
    unit.write_text(fmt)
    assert not run(ref, "-std=c17", "-fno-builtin", unit, "-o", exe)
    expected = run(exe)
    # Darwin normalizes subnormal %a output to a leading 1. Our Linux ABI
    # keeps the minimum normal exponent and an explicit 0 before the point.
    lines = expected.splitlines(keepends=True)
    for j,x in enumerate(nums):
        if 0 < abs(x) < sys.float_info.min:
            parts = lines[j].decode().split("|")
            assert float.fromhex(parts[8]) == x
            parts[8] = x.hex().replace("p-1022","").rstrip("0")+"p-1022"
            scaled = round(math.ldexp(abs(x),1022+20))
            sign = "-" if x<0 else ""
            parts[9] = sign+"0X"+f"{scaled>>20:X}.{scaled%2**20:05X}P-1022".zfill(16-len(sign))
            lines[j] = "|".join(parts).encode()
    expected = b"".join(lines)
    for level in ("-O0","-O1"):
        assert not run(candidate,level,"--verify-each","-fintegrated-as",
                       "--linux-static","--ld="+str(build/"iron-ld"),
                       unit,root/"runtime/format.c",build/"libiron.a","-o",exe)
        actual = run(*prefix,exe)
        for j,(got,want) in enumerate(zip(actual.splitlines(),expected.splitlines())):
            assert got==want,(level, j, got, want)
        assert actual==expected
        print(level,len(actual),"formatted bytes matched")
