"""Test every signed 32- and 64-bit power-of-two divisor with exact integer arithmetic."""
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile

candidate = Path(sys.argv[1]).resolve()
reference = sys.argv[2]
fixture = Path(__file__).with_suffix('.c')
rng = random.Random(815128)

def run(*args):
    result = subprocess.run(args, capture_output=True, timeout=40)
    assert result.returncode == 0 and not result.stderr, (args, result.returncode, result.stderr[:800])
    return result.stdout

def literal(n, width):
    if n == -(1 << (width - 1)):
        return 'INT_MIN' if width == 32 else 'LONG_MIN'
    return str(n) + ('L' if width == 64 else '')

source = ['#include <limits.h>', '#include <stdio.h>']
calls = []
cases = []
expected = bytearray()
for width, typ in [(32,'int'), (64,'long')]:
    bound = 1 << (width - 1)
    values = {rng.randrange(-bound, bound) for _ in range(128)}
    for bit in range(width):
        for sign in (1,-1):
            for delta in (-1,0,1):
                x = sign * (1 << bit) + delta
                if -bound <= x < bound:
                    values.add(x)
    values = sorted(values)
    source.append('static const ' + typ + ' input' + str(width) + '[] = {' +
                  ','.join(literal(x,width) for x in values) + '};')
    for bit in range(width):
        for sign in (1,-1):
            d = sign * (1 << bit)
            if d == bound:
                continue
            # INT_MIN/-1 and LONG_MIN/-1 are undefined for both operations.
            first = int(d == -1)
            name = 'case' + str(len(calls))
            c = literal(d,width)
            source.append(f'''static int {name}(void) {{
                long out[{len(values)-first}][2];
                for (int j={first}; j<{len(values)}; j++) {{
                    {typ} x = input{width}[j];
                    out[j-{first}][0] = x / ({c});
                    out[j-{first}][1] = x % ({c});
                }}
                return fwrite(out,1,sizeof out,stdout) != sizeof out;
            }}''')
            calls.append('if (' + name + '()) return 1;')
            for x in values[first:]:
                q = abs(x) // abs(d)
                if (x < 0) != (d < 0):
                    q = -q
                expected.extend(struct.pack('<qq', q, x - q*d))
                cases.append((width, x, d))
source.append('int main(void) {\n' + '\n'.join(calls) + '\nreturn 0; }')

with tempfile.TemporaryDirectory() as tmp:
    unit = Path(tmp)/'powers.c'
    exe = Path(tmp)/'result'
    unit.write_text('\n'.join(source)+'\n')
    for label, args in [('reference',[reference,'-std=c17','-pedantic-errors']),
                        *[(level,[candidate,level,'--verify-each','-fintegrated-as'])
                          for level in ('-O0','-O1')]]:
        assert not run(*args, fixture, '-o', exe)
        assert not run(exe)
        assert not run(*args, unit, '-o', exe)
        data = run(exe)
        assert len(data) == len(expected), (label,len(data),len(expected))
        if data != expected:
            for j, case in enumerate(cases):
                a,b = [struct.unpack_from('<qq',buf,16*j) for buf in (data,expected)]
                assert a == b, (label,case,a,b)
        if label == 'reference':
            continue
        asm = Path(tmp)/'powers.s'
        assert not run(*args,'-S',unit,'-o',asm)
        code = asm.read_text()
        if label == '-O1':
            assert 'idivq' not in code and 'negq' in code and 'sarq' in code
            ir = run(*args,'--emit-ir',unit)
            assert ir.count(b'sdiv_pow2.') == len(calls)-2
            assert ir.count(b'srem_pow2.') == len(calls)-4
        else:
            assert 'idivq' in code
        print(label, len(calls), 'divisors and',len(cases),'quotient/remainder pairs matched Python and reference')
