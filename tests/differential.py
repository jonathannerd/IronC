"""Two-TU differential tests. All generated arithmetic is bounded or unsigned."""
import argparse
import concurrent.futures
from pathlib import Path
import random
import shlex
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser()
p.add_argument('compiler',type=Path)
p.add_argument('--count',type=int,default=32)
p.add_argument('--seed',type=int,default=97000)
p.add_argument('--jobs',type=int,default=3)
args=p.parse_args()
cc=args.compiler.resolve()
ref=root/'scripts/clang-x86' if sys.platform=='darwin' else 'cc'
header="""#ifndef TEST_H
#define TEST_H
typedef struct { double weight; unsigned data; } Pair;
typedef unsigned (*Step)(unsigned, unsigned);
extern unsigned visits;
Pair transform(Pair, Step, unsigned *, unsigned);
#endif
"""
def generate(seed):
    rng=random.Random(seed)
    def value(depth):
        if not depth:
            return rng.choice(['p.data','*item','i','visits',f'{rng.getrandbits(32)}u'])
        return '(%s %s %s)'%(value(depth-1),rng.choice(['+','-','*','|','^','&']),value(depth-1))
    impl=f"""#include "demo.h"
unsigned visits;
static unsigned rotate(unsigned x) {{return (x << 5) | (x >> 27);}}
Pair transform(Pair p, Step step, unsigned *array, unsigned n) {{
    for (unsigned i=0;i<n;i++){{
        unsigned *item=&array[(i*{rng.randrange(1,8)}u + 1u)%7u];
        ++visits;
        switch ((p.data ^ i) % 4u) {{
        case 0: *item=step({value(2)},i);break;
        case 1: p.data=rotate({value(3)});
        case 2: *item ^= {value(2)}; break;
        default: p.data+=*item; continue;
        }}
        p.weight+=(double)(*item & 31u) * 0.25;
        if(((i%2u) && (({value(1)}^i)&8u)) || *item==0u) p.data=step(*item,p.data);
        else p.data^={value(2)};
    }}
    return p;
}}
"""
    data=', '.join(f'{rng.getrandbits(32)}u' for _ in range(7))
    caller=f"""#include <stdio.h>
#include "demo.h"
static unsigned rotate(unsigned x) {{return (x >> 3) | (x << 29);}}
static unsigned step(unsigned a,unsigned b) {{return rotate(a) + b;}}
int main(void){{
    unsigned cells[7]={{{data}}};
    Pair p={{1.25,{rng.getrandbits(32)}u}};
    for(int i=0;i<5;i++){{
        p=transform(p,step,cells,{rng.randrange(5,19)}u+i);
        printf("%u %.2f %u",p.data,p.weight,visits);
        for(int j=0;j<7;j++) printf(" %u",cells[j]);
        putchar(10);
    }}
    return 0;
}}
"""
    return {'demo.h':header,'caller.c':caller,'impl.c':impl}

def test(seed):
    texts=generate(seed)
    trace=[f'seed {seed}',subprocess.check_output([ref,'--version'],text=True,timeout=10).splitlines()[0]]
    with tempfile.TemporaryDirectory() as folder:
        work=Path(folder)
        for name,text in texts.items():
            (work/name).write_text(text)
        def run(*cmd):
            trace.append(shlex.join(map(str,cmd)))
            result=subprocess.run(cmd,cwd=work,capture_output=True,timeout=20)
            trace.append(f'{result.returncode} {result.stdout!r} {result.stderr!r}')
            assert not result.returncode and not result.stderr,trace[-1]
            return result.stdout
        try:
            run(ref,'-std=c17','-O0','impl.c','caller.c','-o','reference')
            expected=run('./reference')
            assert len(expected.splitlines())==5
            for flag in ('-O0','-O1'):
                run(cc,flag,'--verify-each','caller.c','impl.c','-o',flag[1:])
                assert run('./'+flag[1:])==expected
        except Exception as exc:
            directory=cc.parent/'differential-failures'
            directory.mkdir(exist_ok=True)
            dest=Path(tempfile.mkdtemp(prefix=f'{seed}-',dir=directory))
            for name,text in texts.items():
                (dest/name).write_text(text)
            (dest/'trace.txt').write_text('\n'.join(trace))
            raise RuntimeError(f'Saved case {seed} to {dest}') from exc
    return texts['caller.c']

with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
    completed=set(pool.map(test,range(args.seed,args.seed+args.count)))
print(f'{len(completed)} distinct two-unit programs matched at -O0 and -O1, seeds {args.seed}–{args.seed+args.count-1}')
