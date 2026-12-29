"""Check switch dispatch against a direct mapping and an independent compiler."""
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile

candidate = Path(sys.argv[1]).resolve()
reference = Path(sys.argv[2]).resolve() if '/' in sys.argv[2] else sys.argv[2]
rng = random.Random(1876)
source = ['#include <stdio.h>', 'static int count;']
main = ['int main(void) {']
expected = []
depths = {}

def literal(n):
    if n == -(1 << 63):
        return '(-9223372036854775807L-1)'
    return str(n) + ('UL' if n >= 0 else 'L')

def add(typ, keys, low, high):
    name = 'choose' + str(len(depths))
    size = len(keys)
    dense = keys[-1] - keys[0] == size - 1
    depths[name] = size, dense
    indices = list(keys)
    rng.shuffle(indices)
    table = {k:rng.randrange(1, 1 << 30) for k in indices}
    source.append(f'int {name}({typ} x) {{ switch ((++count, x)) {{')
    for k,v in table.items():
        source.append(f'case {literal(k)}: return {v};')
    source.append('default: return -1; }}')
    probes = set(keys) | {low, high, 0}
    for k in keys:
        probes.update(v for v in (k-1, k+1) if low <= v <= high)
    probes = sorted(probes)
    expected.extend(table.get(k,-1) for k in probes)
    main.append(f'static {typ} input{name}[] = {{'+','.join(map(literal,probes))+'};')
    main.append(f'for (int i=0;i<{len(probes)};i++) printf("%d\\n",{name}(input{name}[i]));')

for typ,bits,sign in [('int',32,True), ('unsigned',32,False), ('long',64,True), ('unsigned long',64,False)]:
    lo = -(1 << (bits - 1)) if sign else 0
    hi = (1 << (bits - int(sign))) - 1
    add(typ, list(range(lo, lo+8)), lo, hi)
    add(typ, list(range(hi-16, hi+1)), lo, hi)
    add(typ, list(range(-63,65) if sign else range(128)), lo, hi)
    keys = {lo, hi, 0, 1, 1 << (bits - 2), (1 << (bits-1)) - 1}
    while len(keys) < 129:
        keys.add(rng.randint(lo, hi))
    add(typ, sorted(keys), lo, hi)

# The body stays in lexical order even though the dispatch keys are sorted.
source.append('''int falls(int x) {
    int n=0;
    switch (x) {
    case 8: n+=1;
    case 3: n+=2; break;
    default: n+=4;
    case -1: n+=8; break;
    case 9: case 11: case 40: case 23: case 5: n+=16; break;
    }
    switch (x) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: n+=32;
    }
    return n;
}''')
main += ['for(int i=-2;i<=41;++i) printf("%d\\n",falls(i));', f'return count!={len(expected)};', '}']
for i in range(-2,42):
    expected.append({8:3, 3:2, -1:8, 9:16, 11:16, 40:16, 23:16, 5:16}.get(i,12) + 32*(0<=i<=7))
output = ''.join(f'{v}\n' for v in expected).encode()

def run(*args, want=b''):
    p = subprocess.run(args, cwd=work, timeout=40, capture_output=True)
    assert (p.returncode,p.stdout,p.stderr)==(0,want,b''), (args,p.returncode,p.stdout[:100],p.stderr[:600])

def depth(body):
    edges = {}
    for row in body.splitlines():
        if row.startswith('B'):
            label = row[:-1]
            edges[label] = []
        if row.strip().startswith(('br.', 'jmp.')):
            edges[label] = re.findall(r'B\d+',row)
    def visit(label):
        children = edges[label]
        return int(len(children)==2) + max((visit(c) for c in children),default=0)
    return visit(next(iter(edges)))

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    (work/'switch.c').write_text('\n'.join(source+main)+'\n')
    run(reference,'-std=c17','-O1','switch.c','-o','reference')
    run(work/'reference',want=output)
    for level in ('-O0','-O1'):
        flags = [candidate,level,'--verify-each','-fintegrated-as']
        run(*flags,'switch.c','-o','sample')
        run(work/'sample',want=output)
        run(*flags,'--emit-ir','switch.c','-o','switch.ir')
        maximum = {True:0,False:0}
        for body in (work/'switch.ir').read_text().split('func ')[1:]:
            name,code = body.split('\n',1)
            if name not in depths:
                continue
            n,dense = depths[name]
            length = depth(code)
            if level=='-O0':
                assert length==n,(name,length,n)
            else:
                bound = (n-1).bit_length() + (1 if dense else 2)
                assert length<=bound,(name,length,bound)
            maximum[dense] = max(maximum[dense], length)
        assert all(maximum.values())
        print(level,len(expected),'switch results matched, max dense/sparse comparisons',maximum[True],maximum[False])
    (work/'bad.c').write_text('int f(unsigned i){switch(i){case -1:return 1;\ncase 4294967295U:return 0;} return 2;}')
    p = subprocess.run([candidate,'-c','bad.c','-o','bad.o'],cwd=work,capture_output=True,timeout=10)
    assert p.returncode==1 and b'bad.c:2:' in p.stderr and b'duplicate case' in p.stderr and not (work/'bad.o').exists(),p
