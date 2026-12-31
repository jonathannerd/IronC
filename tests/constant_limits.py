"""Check target-width constant arithmetic without overflowing the testing host."""
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
fixture = Path(__file__).resolve().with_suffix('.c')
rng = random.Random(325741)
valid = []
invalid = []

for width, suffix in [(32, ''), (64, 'L')]:
    limit = 1 << (width - 1)
    def literal(x):
        if x == -limit:
            return '(-' + str(limit-1) + suffix + '-1)'
        return '(' + str(x) + suffix + ')'

    def pair(x, op, y, answer):
        expr = literal(x) + op + literal(y)
        if -limit <= answer < limit:
            valid.append(f'_Static_assert(({expr})=={literal(answer)}, "exact result");')
        else:
            invalid.append('static ' + ('long' if width == 64 else 'int') + ' x=' + expr + ';')

    for delta in (-1, 0, 1):
        for sign in (1, -1):
            edge = limit-1 if sign == 1 else -limit
            step = sign * rng.randrange(2,limit//2)
            pair(edge-step, '+', step+delta, edge+delta)
            pair(edge-step, '-', -step-delta, edge+delta)
            for factor in (2, 3, 17, 65537, rng.randrange(100,limit//3)):
                v = edge // factor + delta
                pair(v, '*', factor, v*factor)
                pair(-v, '*', -factor, v*factor)
    for op in ('/', '%', '*'):
        pair(-limit, op, -1, limit)
    pair(-1, '*', -limit, limit)
    for shift in range(width):
        v = (limit-1) >> shift
        pair(v, '<<', shift, v << shift)
    for shift in (width, width+1, -1, 4294967296):
        for op in ('<<','>>'):
            invalid.append(f'_Static_assert((1{suffix} {op} ({shift}L)) || 1,"shift");')
    invalid.extend([f'int a = 1{suffix} << {width-1};',
                    f'int b = (-1{suffix}) << 0;',
                    f'int c = -{literal(-limit)};',
                    f'int d = {literal(limit-1)} - {literal(-limit)};'])

invalid.extend(['enum { X = 2147483647 + 1 };',
                '_Static_assert(2147483647 + 1 < 0,"overflow");',
                'int f(int n){switch(n){case 2147483647+1: return 1;} return 0;}',
                'unsigned data[(2147483647+1) < 0];',
                'int x = 1U << 32;', 'int x = 1u >> -1;', 'int x = 1UL >> 64;',
                '#if 9223372036854775807 + 1\n#endif',
                '#if 1 << 64\n#endif'])
for name,width in [('char',8),('short',16),('int',32),('long',64)]:
    for suffix in ('f','','L'):
        invalid.extend([f'signed {name} x = 0x1p{width-1}{suffix};',
                        f'signed {name} x = -0x1p{width}{suffix};',
                        f'unsigned {name} x = 0x1p{width}{suffix};',
                        f'unsigned {name} x = -1.0{suffix};'])
invalid.extend(['signed char x = -129.0;', 'int x = -2147483649.0;',
                'unsigned x = -1.01;', 'short x = 32768.25;',
                '_Static_assert((signed char)128.0 < 0,"narrowed");'])
invalid = list(dict.fromkeys(invalid))

# The expression may fold to an integer while still using forbidden
# operands. Check those constraints separately from arithmetic range.
forms = [f'int f(void), g; _Static_assert({expr}, "invalid operand");' for expr in (
    '1.0 < 2.0', '(int)(1.0 + 2.0)', '(int)-3.75', '(int)(+3.75)', '(int)(double)1',
    '(int)(long double)2.5', '!(void *)0', '(long)(void *)1', '1 || (void *)0',
    '1 || 3.5', '1 || f()', '1 || g', '1 ? 42 : g', '(int)(1 ? 42 : 2.0)')]
forms.extend(['int a[1.0 < 2.0];', 'enum E{A = (int)(2.5 * 3)};',
              'struct Bits{int bits : (1.0 < 3.0);};', '_Alignas(1.0 < 2.0) char x;',
              'int a[3] = {[1.0 < 2.0] = 1};',
              'int f(int x){switch(x){case (int)(2.0+3.0): return 1;}return 0;}',
              'int *p = (int)(1.0 - 1.0);', 'int f(int *p){return p == (1.5 > 2.5);}',
              'int *f(int *p){return p ? p : (int)(1.0-1.0);}',
              'int n; int a[1 ? 3 : n];',
              'int f(void){int n=0; int a[1 ? 3 : n]; _Static_assert(sizeof a==12,"vla");}'])

def run(*cmd):
    r = subprocess.run(cmd,capture_output=True,timeout=20)
    assert (r.returncode,r.stdout,r.stderr)==(0,b'',b''),(cmd,r.returncode,r.stderr[:600])

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    source = work/'limits_test.c'
    exe = work/'result'
    source.write_text(fixture.read_text()+'\n'+'\n'.join(valid)+'\n')
    run(ref,'-std=c17','-pedantic-errors',source,'-o',exe)
    run(exe)
    # Clang accepts this skipped comma but warns about the unused operand.
    source.write_text(source.read_text() + '_Static_assert(1 || (2, 3), "skipped comma");\n')
    for level in ('-O0','-O1'):
        flags = [cc,level,'--verify-each','-fintegrated-as']
        run(*flags,source,'-o',exe)
        run(exe)
        print(level,len(valid),'generated arithmetic assertions and boundary fixture passed')
    original = exe.read_bytes()
    for text in invalid + forms:
        source.write_text(text+'\n')
        r = subprocess.run([*flags,'-c',source,'-o',exe],timeout=15,capture_output=True)
        assert r.returncode == 1 and not r.stdout,(text,r)
        assert re.search(rb'limits_test.c:\d+:\d+: error: ',r.stderr),(text,r.stderr)
        if text in invalid:
            assert re.search(rb'signed overflow|invalid shift count|integer constant out of range',r.stderr),(text,r.stderr)
        else:
            assert re.search(rb'integer constant expression|pointer conversion|null pointer constant',r.stderr),(text,r.stderr)
        assert exe.read_bytes()==original and not list(work.glob('.ironc.*'))
    print(len(invalid)+len(forms),'invalid constant expressions diagnosed with preserved output')
