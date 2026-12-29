"""Compare x87 constants and executed operations with an x86-64 C compiler."""
from pathlib import Path
import random
import subprocess
import sys
import tempfile

candidate = Path(sys.argv[1]).resolve()
reference = sys.argv[2]
rng = random.Random(8721)


def hexadecimal(low, high):
    sign = rng.choice(["", "-"])
    return f"{sign}0x1.{rng.getrandbits(84):021x}p{rng.randint(low, high)}L"


literals = [
    "0.0L", "-0.0L", "+(-0.0L)", "-0.5f", "0.1", "0xffffffffffffffffUL",
    "0x1p-16445L", "0x1p-16382L", "1e-4950L", "1e4932L",
    "0x1.fffffffffffffffep16383L", "0x1.ffffffffffffffffp0L",
    "0x1.0000000000000001p0L", "0x1.000000000000000100001p0L",
    "0x1.fffffffffffffffep-16384L", "0x1.fffffffffffffffep-16383L",
    "1.0000000000000000000542101086242752217003726400434970855712890625L",
    "1.00000000000000000005421010862427522170037264004349708557128906251L",
]
for _ in range(128):
    literals += [hexadecimal(-16445, 16383),
                 f"{rng.randint(10**39, 10**40-1)}e{rng.randint(-4988, 4891)}L"]
pairs = [
    ("-0.0L", "1.5L"), ("-1.0L", "1.0L"), ("1.0L", "0x1p-64L"),
    ("0x1.0000000000000002p0L", "0x1p-64L"),
    ("0x1p-16445L", "2.0L"), ("0x1.8p-16444L", "-2.0L"),
    ("0x1.fffffffffffffffep-16383L", "0x1.0000000000000002p0L"),
    ("0x1.aaaaaaaaaaaaaaaap-16382L", "0.75L"),
]
pairs += [(hexadecimal(-8000, 8000), hexadecimal(-8000, 8000)) for _ in range(100)]
pairs += [(hexadecimal(-64, 64), hexadecimal(-64, 64)) for _ in range(128)]
narrow = ["-0.0L", "0x1p-150L", "0x1p-1075L", "0x1.0000000000001p0L",
          "0x1.0000000000001002p0L", "0x1.0000010000000002p0L"]
narrow += [hexadecimal(-1100, 126) for _ in range(128)]
integer = [hexadecimal(-2, 62) for _ in range(128)]

# Only the first ten bytes of a stored x87 number have defined contents.
expressions = [f"({a}){op}({b})" for a, b in pairs for op in "+-*/"]
arrays = {"constants": ("long double", literals, 10),
          "left": ("long double", [a for a, b in pairs], 10),
          "right": ("long double", [b for a, b in pairs], 10),
          "folded": ("long double", expressions, 10),
          "single": ("float", narrow, 4), "binary": ("double", narrow, 8),
          "whole": ("long", [f"(long)({x})" for x in integer], 8)}
source = "#include <stdio.h>\n"
for name, (kind, items, width) in arrays.items():
    source += f"static {kind} {name}[]={{" + ",\n".join(items) + "};\n"
source += "int main(void) {\n"
fields = []
for name in ("constants", "folded", "single", "binary", "whole"):
    kind, items, width = arrays[name]
    fields.extend((name, x, width) for x in items)
    source += f"for(int i=0;i<{len(items)};i++) fwrite(&{name}[i],1,{width},stdout);\n"
source += f"for(int j=0;j<{len(pairs)};j++) {{ long double x=left[j], y=right[j], z;\n"
for op in "+-*/":
    source += f"z=x{op}y; fwrite(&z,1,10,stdout);\n"
source += "} return 0; }\n"
fields.extend(("runtime", x, 10) for x in expressions)

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    unit = work / "extended.c"
    unit.write_text(source)
    expected = None
    for name, tool in [("ref", [reference, "-std=c17", "-O0"])] + [
        (opt, [candidate, opt, "--verify-each", "-fintegrated-as"]) for opt in ("-O0", "-O1")
    ]:
        exe = work / name
        r = subprocess.run([*tool, unit, "-o", exe], timeout=90, capture_output=True)
        if r.returncode or r.stdout or r.stderr:
            raise RuntimeError((tool, r.returncode, r.stdout[:500], r.stderr[:1500]))
        r = subprocess.run([exe], timeout=10, capture_output=True, check=True)
        assert not r.stderr and len(r.stdout) == sum(w for _, _, w in fields)
        if expected is None:
            expected = r.stdout
            continue
        offset = 0
        for where, expression, width in fields:
            want = expected[offset:offset+width]
            got = r.stdout[offset:offset+width]
            assert got == want, (name, where, expression, got.hex(), want.hex())
            offset += width
        print(name, len(fields), "x87 results matched including", len(expressions), "runtime operations")
