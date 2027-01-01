"""Check signed-immediate boundaries, both encoders, and equivalent unsigned rewrites."""
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
rng = random.Random(681275)
mask = (1<<64)-1
values = [0,1,127,128,(1<<31)-1,1<<31,(1<<32)-1,1<<63,mask]
values += [rng.getrandbits(64) for _ in range(64)]
constants = [-2147483649,-2147483648,-129,-128,-1,0,1,3,33,127,128,2147483647,
             2147483648,4294967295,4294967296]
ops = ['+','-','*','&','|','^','<<','>>']
source = ['#include <stdio.h>', 'typedef unsigned long U;']
expected = bytearray()
names = []
for op in ops:
    for n in ([1,7,31,32,63] if op in ('<<','>>') else constants):
        name = 'f'+str(len(names))
        names.append(name)
        expr = f'x {op} {n & mask}UL'
        # A second form must produce the same result, including wraparound.
        alternate = {'+':f'x-({(-n)&mask}UL)', '-':f'x+{(-n)&mask}UL',
                     '*':f'{n&mask}UL*x', '&':f'~(~x|{~n & mask}UL)',
                     '|':f'~(~x&{~n & mask}UL)', '^':f'(~x)^{~n&mask}UL',
                     '<<':f'x*{1<<(n&63)}UL', '>>':f'x/{1<<(n&63)}UL'}[op]
        source += [f'U {name}(U x){{return {expr};}}',
                   f'U {name}b(U x){{return {alternate};}}']
        for x in values:
            y = n & mask
            result = {'+':lambda:x+y,'-':lambda:x-y,'*':lambda:x*y,'&':lambda:x&y,
                      '|':lambda:x|y,'^':lambda:x^y,'<<':lambda:x<<y,'>>':lambda:x>>y}[op]()
            expected.extend((result & mask).to_bytes(8,'little'))
source += ['U data[]={'+','.join(str(v)+'UL' for v in values)+'};',
           'U (*fn[])(U)={'+','.join(f'{n},{n}b' for n in names)+'};',
           'int main(void){ for(unsigned i=0;i<sizeof fn/sizeof *fn;i+=2)',
           'for(unsigned j=0;j<sizeof data/sizeof *data;j++){U a=fn[i](data[j]);',
           'if(a!=fn[i+1](data[j]))return 1; fwrite(&a,8,1,stdout);}return 0;}']

def run(*cmd):
    r=subprocess.run(cmd,cwd=work,capture_output=True,timeout=30)
    assert not r.returncode and not r.stderr,(cmd,r.returncode,r.stderr[:500])
    return r.stdout

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    unit=work/'ops.c'
    unit.write_text('\n'.join(source)+'\n')
    for i,flags in enumerate(([ref,'-std=c17'],[cc,'-O0','-fintegrated-as'],
                              [cc,'-O1','--verify-each'],[cc,'-O1','--verify-each','-fintegrated-as'])):
        out=work/f'check{i}'
        assert not run(*flags,unit,'-o',out)
        assert run(out)==expected,flags
    asm=work/'ops.s'
    run(cc,'-O1','-S',unit,'-o',asm)
    text=asm.read_text()
    assert 'imulq $33, %rax' in text and 'shrq $63, %rax' in text
    assert not re.search(r'(?:add|sub|imul|xor|or|and)q \$(?:2147483648|4294967295),',text)
    print(len(names),'metamorphic pairs,',len(expected)//8,'unsigned results matched Python and reference at both levels')
