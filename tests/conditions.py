"""Exercise x86 flag branches, immediate limits and values with multiple uses."""
from pathlib import Path
import operator
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ops = {'==':operator.eq, '!=':operator.ne, '<':operator.lt, '>':operator.gt,
       '<=':operator.le, '>=':operator.ge}
expected = bytearray()
source = ['#include <stdio.h>']
main = ['int main(void) {']
for index,(typ,bits,sign) in enumerate([('int',32,1), ('unsigned',32,0),
                                        ('long',64,1), ('unsigned long',64,0)]):
    lo = -(1 << (bits-1)) if sign else 0
    hi = (1 << (bits-sign)) - 1
    inputs = sorted({x for x in [lo,lo+1,-2147483649,-2147483648,-129,-128,-1,0,1,127,128,
                                 2147483647,2147483648,4294967295,hi-1,hi] if lo<=x<=hi})
    def number(x):
        if x==-(1<<63):
            return '(-9223372036854775807L-1)'
        return str(x)+('' if sign else 'U')+('L' if bits==64 else '')
    array = f'data{index}'
    main.append(f'static {typ} {array}[]={{'+','.join(map(number,inputs))+'};')
    for j,(op,test) in enumerate(ops.items()):
        name = f'branch{index}_{j}'
        source.append(f'void {name}({typ} x, {typ} y) {{')
        for rhs in inputs:
            source.append(f"if (x {op} ({typ})({number(rhs)})) putchar(49); else putchar(48);")
        source.append(f"if (x {op} y) putchar(49); else putchar(48);")
        source.append(f"int a=x {op} y; if(a) putchar(49); else putchar(48); putchar(a+48); }}")
        main.append(f'for(int i=0;i<{len(inputs)};++i) {name}({array}[i],{array}[{len(inputs)-1}-i]);')
        for x,y in zip(inputs,reversed(inputs)):
            expected.extend(48+test(x,v) for v in inputs+[y,y,y])
source += ['int flag(int x){if(x<123)return 7;return 2;}',
           'int bit(int x){return x<123;}',
           'int real(double x){if(x<0.0)return 7;return 2;}']
main += ['return flag(122)!=7 || flag(123)!=2 || bit(0)!=1 || bit(123)!=0 ||',
         '       real(-0.0)!=2 || real(-1.0)!=7 || real(1.0)!=2;', '}']

def run(*args,want=b''):
    p=subprocess.run(args,cwd=work,timeout=40,capture_output=True)
    if (p.returncode,p.stdout,p.stderr)!=(0,want,b''):
        offset=next((j for j,(a,b) in enumerate(zip(p.stdout,want)) if a!=b),None)
        raise RuntimeError((args,p.returncode,p.stderr[:400],len(p.stdout),offset))

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/'unit.c').write_text('\n'.join(source+main)+'\n')
    for level in ['-O0','-O1']:
        flags=[cc,level,'--verify-each']
        run(*flags,'-fintegrated-as','unit.c','-o','sample')
        run(work/'sample',want=expected)
        run(*flags,'-S','unit.c','-o','unit.s')
        asm=(work/'unit.s').read_text()
        flag=asm.split('flag:\n',1)[1].split('.globl',1)[0]
        bit=asm.split('bit:\n',1)[1].split('.globl',1)[0]
        assert 'setl' in bit,bit
        if level=='-O1':
            assert 'setl' not in flag and re.search(r'cmpq \$123, %rax\n  jge \.?L',flag),flag
            assert not re.search(r'jmp (\.?L\d+)\n\1:',asm)
        else:
            assert 'setl' in flag,flag
        print(level,len(expected),'integer condition bytes and comparison assembly passed')
