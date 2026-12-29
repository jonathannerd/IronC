"""Compare folded and executed complex components with an x86-64 C reference.

Restrict division to exactly representable quotients. C libraries and compilers
can legally differ in their intermediate precision for general division.
"""
from pathlib import Path
import random
import subprocess
import sys
import tempfile

compiler = Path(sys.argv[1]).resolve()
reference = sys.argv[2]
rng = random.Random(229071)
source = """#include <stdio.h>
#ifdef __IRONC__
#include <complex.h>
#define MAKE(x,y) __iron_complex(x,y)
#else
#define MAKE(x,y) __builtin_complex(x,y)
#endif
"""
fields = []
main = "int main(void) {\n"
for tag, kind, suffix, width, span in [
    ("f", "float", "f", 4, 20),
    ("d", "double", "", 8, 250),
    ("l", "long double", "L", 10, 3000),
]:
    def number(bits, exponent):
        return f"{bits}.0{suffix}" if exponent == 0 else (
            f"{'-' if bits<0 else ''}0x{abs(bits):x}p{exponent}{suffix}")

    def pair(a, b, e):
        return f"MAKE(({number(a,e)}),({number(b,e)}))"

    inputs = []
    for i in range(96):
        a, b = (rng.randint(-1000, 1000) for _ in range(2))
        c, d = rng.choice([(1, 1), (-1, 1), (1, -1), (-1, -1)])
        if abs(a) == abs(b) or not a or not b:
            a, b = -31, 45
        inputs.append((pair(a, b, rng.randint(-span, span)),
                       pair(c, d, rng.randint(-span, span))))
    expressions = [f"({x}){op}({y})" for x, y in inputs for op in "+-*/"]
    ordinary_count=len(inputs)
    if tag=="l":
        # The quotient fits x87 even though the squares overflow or underflow.
        for i in range(128):
            e=rng.randint(9000,16000)*rng.choice((-1,1))
            a=pair(2*i+3,-7*i-5,e+rng.randint(-100,100))
            b=pair(1,rng.choice((1,-1)),e)
            expressions.append(f"({a})/({b})")
            inputs.append((a,b))
    ty = f"{kind} _Complex"
    for label, values in [("a", [x for x,y in inputs]), ("b", [y for x,y in inputs]),
                          ("fold", expressions)]:
        source += f"static {ty} {label}{tag}[]={{" + ",\n".join(values) + "};\n"
    # Skip x87 padding in each half of the in-memory representation.
    source += f"""static void emit{tag}({ty} z) {{
        unsigned char *p=(unsigned char *)&z;
        fwrite(p,1,{width},stdout);
        fwrite(p+sizeof({kind}),1,{width},stdout);
    }}
    """
    main += f"for(int i=0;i<{len(expressions)};i++) emit{tag}(fold{tag}[i]);\n"
    main += f"for(int j=0;j<{ordinary_count};j++) {{\n"
    for op in "+-*/":
        main += f"emit{tag}(a{tag}[j]{op}b{tag}[j]);\n"
    main += "}\n"
    if len(inputs)>ordinary_count:
        main += f"for (int i={ordinary_count};i<{len(inputs)};i++) emit{tag}(a{tag}[i]/b{tag}[i]);\n"
    fields += [(kind, phase, expr, width*2) for phase in ("folded", "executed")
               for expr in expressions]

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    unit = work / "arithmetic.c"
    unit.write_text(source + main + "return 0; }\n")
    expected = None
    for name, tool in [("reference", [reference, "-std=c17", "-O0"])] + [
        (opt, [compiler, opt, "--verify-each", "-fintegrated-as"]) for opt in ("-O0", "-O1")
    ]:
        exe = work / name
        p = subprocess.run([*tool, unit, "-o", exe], capture_output=True, timeout=60)
        if p.returncode or p.stdout or p.stderr:
            raise RuntimeError((tool, p.returncode, p.stdout[:500], p.stderr[:1200]))
        p = subprocess.run([exe], capture_output=True, timeout=10, check=True)
        assert not p.stderr and len(p.stdout) == sum(item[-1] for item in fields)
        if expected is None:
            expected = p.stdout
            continue
        off = 0
        for kind, phase, expr, size in fields:
            got, want = p.stdout[off:off+size], expected[off:off+size]
            assert got == want, (name, kind, phase, expr, got.hex(), want.hex())
            off += size
        print(name, len(fields), "complex results matched, including", len(fields)//2, "executed")
