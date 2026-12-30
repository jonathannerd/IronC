"""Check scaled x86 addressing against integer models and inspect the selected operands."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

compiler = Path(sys.argv[1]).resolve()
source = ['#include <stdio.h>']
main = ['int main(void){']
expected = bytearray()
mask = (1<<64) - 1
types = [('signed char',1), ('short',2), ('int',4), ('long',8)]
for k,(typ,size) in enumerate(types):
    # Materialize signed boundary values and read on both sides of a midpoint.
    limit = 1 << (8*size-1)
    values = [(i*311+13) % (2*limit) - limit for i in range(257)]
    values[0] = -limit+1
    values[-1] = limit-1
    source.append(f'long read{k}(const volatile {typ} *a,long i){{return a[i];}}')
    source.append(f'const {typ} *ptr{k}(const {typ} *a,long i){{return a+i;}}')
    main.append(f'static const {typ} a{k}[] = {{'+','.join(str(v)+'L' for v in values)+'};')
    main.append(f'for(long i=-128;i<=128;++i) {{ long v=read{k}(a{k}+128,i);'
                f'if(v!=*ptr{k}(a{k}+128,i))return 1; printf("%ld\\n",v); }}')
    for v in values:
        expected.extend(f'{v}\n'.encode())

source.append('''
unsigned long scaled(unsigned long a,unsigned long b){return a+(b<<3);}
unsigned long narrow(unsigned long a,unsigned b){return a+(b<<3);}
unsigned long shared(unsigned long a,unsigned long b){
    unsigned long t=b<<2; return (a+t)^t;
}
long pressure(const int *p, int i){
    return p[i] + (p[i+1] + (p[i+2] + (p[i+3] + (p[i+4] + (p[i+5] + p[i+6])))));
}
''')
main.append('''for(unsigned long i=0;i<1024;i++) {
    unsigned long x=0x0100800000000313UL*i+0x40ffffffUL;
    printf("%lu %lu %lu\\n",scaled(i,x),narrow(i,(unsigned)x),shared(i,x));
}
int p[7]={5,6,7,8,9,10,11};
return pressure(p+2,-2)!=56;
}''')
for i in range(1024):
    x = (0x0100800000000313*i+0x40ffffff) & mask
    expected.extend(f'{(i+8*x)&mask} {i+((8*x)&0xffffffff)} {((i+4*x)^(4*x))&mask}\n'.encode())

def run(*cmd,want=b''):
    p = subprocess.run(cmd,cwd=work,timeout=30,capture_output=True)
    if (p.returncode,p.stdout,p.stderr)!=(0,want,b''):
        raise RuntimeError((cmd,p.returncode,p.stderr[:500],p.stdout[:150]))

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    (work/'address.c').write_text('\n'.join(source+main))
    for opt in ('-O0','-O1'):
        flags = [compiler,opt,'--verify-each','-fintegrated-as','address.c']
        run(*flags,'-o','test')
        run(work/'test',want=expected)
        run(*flags,'-S','-o','address.s')
        asm = (work/'address.s').read_text()
        for k,(_,size) in enumerate(types):
            body = asm.split(f'read{k}:\n',1)[1].split('.globl',1)[0]
            indexed = re.findall(r'mov \(%\w+,%\w+,(\d+)\),',body)
            assert indexed==([str(size)] if opt=='-O1' else []),(opt,k,body)
        if opt=='-O1':
            body = asm.split('scaled:\n',1)[1].split('.globl',1)[0]
            assert re.search(r'leaq \(%\w+,%\w+,8\)',body),body
        print(opt,'1028 indexed reads and pointer results, 3072 integer results and spill case passed')
