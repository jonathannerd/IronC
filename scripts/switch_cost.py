"""Compare two hosted compilers on identical generated C switch statements."""
from pathlib import Path
import argparse
import random
import struct
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument("before", type=Path)
parser.add_argument("after", type=Path)
args = parser.parse_args()
compilers = [p.resolve() for p in (args.before, args.after)]

def measure(*cmd, expected=b''):
    start = time.perf_counter()
    p = subprocess.run(cmd, capture_output=True, cwd=work, timeout=30)
    elapsed = time.perf_counter() - start
    if (p.returncode,p.stdout,p.stderr) != (0,expected,b''):
        raise RuntimeError((cmd,p))
    return round(elapsed*1000, 2)

with tempfile.TemporaryDirectory(dir=compilers[1].parent) as tmp:
    work = Path(tmp)
    for step in (1, 101):
        # All 128 hits and 128 misses per cycle, in a permuted order.
        keys = [(k-64)*step for k in range(128)]
        random.Random(3456).shuffle(keys)
        values = {k:(j*113+17)%179 for j,k in enumerate(keys)}
        function = 'int choose(int x) {switch (x) {\n' + ''.join(
            f'case {k}: return {v};\n' for k,v in values.items()) + 'default: return -1;}}\n'
        (work/'unit.c').write_text(function)
        (work/'many.c').write_text(''.join(function.replace('choose',f'choose{i}') for i in range(16)))
        (work/'main.c').write_text(f'''#include <stdio.h>
int choose(int);
int main(void) {{
    unsigned result=0;
    for (int i=0; i<2097152; ++i)
        result += choose((((i*53)&255) - 128) * {step});
    printf("%u\\n",result);
    return 0;
}}
''')
        expected = f'{(sum(values.values())-128)*8192}\n'.encode()
        results = []
        for j,cc in enumerate(compilers):
            cmd = [cc,'-O1','--verify-each','-fintegrated-as']
            measure(*cmd,'unit.c','main.c','-o',f'run{j}')
            measure(*cmd,'--target=x86_64-linux-gnu','-c','unit.c','-o','unit.o')
            data = (work/'unit.o').read_bytes()
            # IronC's ELF section index 1 is .text.
            shoff, = struct.unpack_from('<Q',data,40)
            size, = struct.unpack_from('<Q',data,shoff+64+32)
            results.append((size,[],[]))
            measure(work/f'run{j}',expected=expected)
        for trial in range(3):
            for j in ([0,1] if trial%2==0 else [1,0]):
                _,build,run = results[j]
                build.append(measure(compilers[j],'-O1','--verify-each','-fintegrated-as',
                                     '--target=x86_64-linux-gnu','-c','many.c','-o','many.o'))
                run.append(measure(work/f'run{j}',expected=expected))
        for path,(size,build,run) in zip(compilers,results):
            print('dense' if step==1 else 'sparse',path.parent.name,size,
                  'text bytes, compile 16 functions (ms)',build,'execution (ms)',run)
