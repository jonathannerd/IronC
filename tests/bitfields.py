"""Mixed-width bit-field packing, signed extraction and integer promotions."""
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile
from reference import clang_reference

cc = Path(sys.argv[1]).resolve()
# IronC follows Clang's wide bit-field promotion policy. GCC has distinct
# extended types such as long:63, which cannot match a standard _Generic arm.
ref = clang_reference(sys.argv[2])
rng = random.Random(41389)
units = [('char',8),('short',16),('int',32),('long',64),('long long',64)]
source = ['''#include <stddef.h>
#include <stdio.h>
#define KIND(x) _Generic(+(x), int: 1, unsigned: 2, long: 3, unsigned long: 4, \
                         long long: 5, unsigned long long: 6)
''']
functions = []
checks = 0
for index in range(48):
    fields = []
    values = []
    statements = []
    inspect = []
    for j in range(8):
        base, bits = rng.choice(units)
        signed = rng.choice([False,True])
        prefix = 'signed' if signed else 'unsigned'
        width = rng.choice([bits,bits-1,1,rng.randint(1,bits)])
        if j == 0 and index < 10:
            base,bits = units[index//2]
            width = bits
            signed = bool(index%2)
            prefix = 'signed' if signed else 'unsigned'
        if j == 0 and 10 <= index < 16:
            base,bits = 'long long',64
            width = 31+(index-10)//2
            signed = bool(index%2)
            prefix = 'signed' if signed else 'unsigned'
        if j and rng.random() < .25:
            fields.append(f'{prefix} {base} : {rng.choice([0,0,1,bits-1])};')
        fields.append(f'{prefix} {base} f{j}:{width};')
        # Values fit the signed range even before assignment. All wrap
        # tests use unsigned fields. Avoid a literal magnitude of 2^63.
        if signed:
            start = -(2**(width-1)) + (width==64)
            last = 2**(width-1)-1
            values.append(f'{start}LL')
            statements.append(f'x.f{j} = {last}LL;')
        else:
            values.append(f'{2**width-1}ULL')
            statements.append(f'x.f{j} += 1U;')
        inspect.extend([f'(unsigned long long)x.f{j}',f'KIND(x.f{j})'])
        checks += 1
    tag = f'R{index}'
    source.append(f'struct {tag} {{ unsigned char head; {" ".join(fields)} unsigned char tail; }};')
    source.append(f'static struct {tag} x{index}={{13,{",".join(values)},91}};')
    source.append(f'static void test{index}(void){{struct {tag} x=x{index};')
    source.append(f'printf("%lu,%lu,%lu ",sizeof(x),_Alignof(struct {tag}),offsetof(struct {tag},tail));')
    fmt = '%u,%u' + ',%llx/%d'*8 + r'\n'
    output = f'printf("{fmt}",(unsigned)x.head,(unsigned)x.tail,{",".join(inspect)});'
    source.extend([output,' '.join(statements),output,'}'])
    functions.append(f'test{index}();')
source.append('int main(void){' + ''.join(functions) + 'return 0;}')

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    path=work/'fields.c'
    path.write_text('\n'.join(source)+'\n')
    def run(*cmd):
        p=subprocess.run(cmd,capture_output=True,cwd=work,timeout=60)
        assert p.returncode==0 and not p.stderr,(cmd,p.returncode,p.stderr[:1000])
        return p.stdout
    assert not run(ref,'-std=c17','-pedantic-errors',path,'-o','ref')
    expected=run(work/'ref').splitlines()
    assert len(expected)==96
    for level in ('-O0','-O1'):
        assert not run(cc,level,'-fintegrated-as','--verify-each',path,'-o','program')
        actual=run(work/'program').splitlines()
        assert len(actual)==len(expected)
        for i,(a,b) in enumerate(zip(actual,expected)):
            assert a==b,(level,i,source[1+i//2*8:3+i//2*8],a,b)
        print(level,checks,'mixed bit-fields before and after updates, 48 record layouts matched')
    bad = ['unsigned char c:9', 'signed short s:17', 'unsigned long l:65',
           'long long l:0', 'unsigned int n:1.0', 'double d:1', 'signed short p:-1']
    for field in bad:
        path.write_text('struct R {'+field+';};\n')
        p=subprocess.run([cc,'-c',path,'-o','bad.o'],cwd=work,capture_output=True,timeout=10)
        assert p.returncode==1 and not p.stdout and re.search(rb'fields.c:1:\d+: error:',p.stderr),(field,p)
        assert not (work/'bad.o').exists()
    print(len(bad),'invalid field declarations rejected')
