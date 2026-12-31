"""Check every four-way assignment map against a simultaneous Python update."""
from itertools import product
from pathlib import Path
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
if '/' in ref:
    ref = Path(ref).resolve()


def cycles(mapping):
    # A node reaches at most one cycle. Count a nontrivial cycle once,
    # even when several independent paths flow into it.
    visited = set()
    count = 0
    for start in range(len(mapping)):
        node = start
        path = set()
        while node not in visited:
            visited.add(node)
            path.add(node)
            node = mapping[node]
        if node in path and mapping[node] != node:
            count += 1
    return count


def run(*args, want=b'', report=False):
    p = subprocess.run(args, cwd=work, capture_output=True, timeout=60)
    if p.returncode or (not report and p.stderr) or p.stdout != want:
        offset = next((i for i, (x, y) in enumerate(zip(p.stdout, want)) if x != y), None)
        raise RuntimeError((args, p.returncode, p.stderr[:600], len(p.stdout), offset))
    return p.stderr


maps = list(product(range(4), repeat=4))
expected = bytearray()
for n in range(9):
    for mapping in maps:
        values = list(range(4))
        for _ in range(n):
            values = [values[index] for index in mapping]
        expected.append(sum(x << (2*i) for i, x in enumerate(values)))

source = ['#include <unistd.h>']
main = ['int main(void) { unsigned char row[256]; for (int n=0;n<=8;n++) {']
for j, mapping in enumerate(maps):
    assignments = ''.join(f'{dst}={"wxyz"[index]};' for dst, index in zip('abcd', mapping))
    source.append(f'static unsigned f{j}(int n,unsigned p,unsigned q,unsigned r,unsigned s) {{'
                  'unsigned a=p,b=q,c=r,d=s; while(n-->0){unsigned w=a,x=b,y=c,z=d;'
                  + assignments + '}return a+4*b+16*c+64*d;}')
    main.append(f'row[{j}]=f{j}(n,0,1,2,3);')
main.append('if(write(1,row,sizeof row)!=sizeof row)return 1;}return 0;}')

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    (work/'maps.c').write_text('\n'.join(source+main)+'\n')
    (work/'swap.c').write_text('int swap(int n,int p,int q){int a=p,b=q;'
                               'while(n-->0){int t=a;a=b;b=t;}return 10*a+b;}\n')
    for name, flags in [('reference', [ref, '-std=c17'])] + [
            (o, [cc, o, '-fintegrated-as', '--verify-each']) for o in ('-O0', '-O1')]:
        run(*flags, Path(__file__).with_suffix('.c').resolve(), '-o', 'mixed')
        run(work/'mixed')
        arguments = Path(__file__).resolve().with_name('parameter_promotion.c')
        run(*flags, arguments, '-o', 'arguments')
        run(work/'arguments')
        report = ['--opt-report'] if name == '-O1' else []
        stats = run(*flags, *report, 'maps.c', '-o', 'maps', report=bool(report))
        run(work/'maps', want=expected)
        if report:
            saves = sum(cycles(mapping) for mapping in maps)
            assert re.findall(rb'cycle saves (\d+)', stats) == [str(saves).encode()], stats
            run(*flags, '--emit-ir', 'swap.c', '-o', 'swap.ir')
            ir = (work/'swap.ir').read_text()
            # Two additional edge moves carry the loop counter. The swap
            # itself still uses five moves and one cycle save.
            assert ir.count('mov.i32') == 7 and 'store.' not in ir, ir
            assert ir.count('load.i32') == 3, ir
            (work/'volatile.c').write_text((work/'swap.c').read_text().replace(
                'int n,', 'volatile int n,'))
            run(*flags, '--emit-ir', 'volatile.c', '-o', 'volatile.ir')
            ir = (work/'volatile.ir').read_text()
            assert ir.count('mov.i32') == 5 and ir.count('store.i32') == 1, ir
            run(*flags, '--emit-ir', arguments, '-o', 'args.ir')
            bodies = {part.splitlines()[0]: part for part in (work/'args.ir').read_text().split('func ')[1:]}
            for name, count in [('around', 2), ('last', 8), ('replace', 0), ('real', 2)]:
                body = bodies[name]
                assert body.count('load.') == count and 'store.' not in body, body
            for name in ('vol', 'atom'):
                body = bodies[name]
                assert body.count('load.i32') == 2 and body.count('store.i32') == 1, body
            assert 'load.i32' in bodies['escape'].split('call.', 1)[1], bodies['escape']
            print(len(maps), 'maps,', len(expected), 'outputs,', saves, 'cycle saves and swap IR passed')
