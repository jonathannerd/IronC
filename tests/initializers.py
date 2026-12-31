"""Replacement initializers, implicit zeroes and sparse ELF pointer arrays."""
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile

compiler=Path(sys.argv[1]).resolve()
reference=sys.argv[2]
fixture=Path(__file__).with_name('overrides.c').resolve()
rng=random.Random(263104)
count=32768
values={}
assignments=[]
for i in range(320):
    index=rng.choice(list(values)) if i%4==3 else rng.randrange(count)
    value=rng.randrange(0,32) if i%9 else None
    values[index]=value
    expr='data+'+str(value) if value is not None else '0'
    # Reject a relocation to the wrong arm, including at overwritten indices.
    if value is None and i%2:
        expr='(int *)(unsigned char)256'
    if i%3 == 1:
        expr=f'(1 ? {expr} : &unused)'
    elif i%3 == 2:
        expr=f'(0 ? &unused : {expr})'
    assignments.append(f'[{index}]={expr}')
expected=[(i*8,v*4) for i,v in sorted(values.items()) if v is not None]
src='extern int data[32], unused;\nint *slots[%d]={\n'%count+',\n'.join(assignments)+'\n};\n'

def run(*cmd):
    result=subprocess.run(cmd,cwd=work,capture_output=True,timeout=30)
    assert (result.returncode,result.stdout,result.stderr)==(0,b'',b''),(cmd,result)

def sections(obj):
    view=obj.read_bytes()
    start=struct.unpack_from('<Q',view,40)[0]
    n,strings=struct.unpack_from('<HH',view,60)
    table=[struct.unpack_from('<IIQQQQIIQQ',view,start+64*i) for i in range(n)]
    for name,_,_,_,offset,size,*_ in table:
        p=table[strings][4]+name
        yield view[p:view.index(b'\0',p)],view[offset:offset+size]

with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/'slots.c').write_text(src)
    quiet='-Wno-initializer-overrides' if sys.platform=='darwin' else '-Wno-override-init'
    run(reference,'-std=c17','-pedantic-errors',quiet,fixture,'-o','reference')
    run(work/'reference')
    for level in ('-O0','-O1'):
        flags=[level,'--verify-each','-fintegrated-as']
        run(compiler,*flags,fixture,'-o','overrides')
        run(work/'overrides')
        flags.append('--target=x86_64-linux-gnu')
        run(compiler,*flags,'-S','slots.c','-o','slots.s')
        asm=(work/'slots.s').read_text()
        assert len(asm)<16384 and asm.count('.quad ')==len(expected),len(asm)
        run(compiler,*flags,'-c','slots.c','-o','slots.o')
        elf=dict(sections(work/'slots.o'))
        assert elf[b'.data']==bytes(count*8)
        actual=[]
        for offset,kind,index,addend in struct.iter_unpack('<QIIq',elf[b'.rela.data']):
            name=struct.unpack_from('<I',elf[b'.symtab'],index*24)[0]
            assert kind==1 and elf[b'.strtab'][name:name+5]==b'data\0'
            actual.append((offset,addend))
        assert actual==expected,(actual[:5],expected[:5])
        print(level,len(assignments),'sparse assignments,',len(actual),'surviving relocations,',
              len(asm),'assembly bytes and both storage durations passed')

def packets():
    """Compute the next scalar independently by flattening a fixed record."""
    fields=['.first']
    for row in range(3):
        fields += [f'.row[{row}]'+s for s in ('.a[0]','.a[1]','.a[2]','.x','.y','.last')]
    fields.append('.end')
    defs=[]
    expected=[]
    for i in range(96):
        values=[0]*len(fields)
        tokens=[]
        for _ in range(4):
            start=rng.randrange(len(fields))
            length=rng.randint(1,len(fields)-start)
            part=rng.sample(range(1,10000),length)
            values[start:start+length]=part
            tokens.append(fields[start]+'='+','.join(map(str,part)))
        defs.append('{'+','.join(tokens)+'}')
        expected.append('{'+','.join(map(str,values))+'}')
    return '''
typedef struct {
    int first;
    struct {int a[3]; struct {int x,y;}; int last;} row[3];
    int end;
} Packet;
static Packet saved[] = { %s };
static int expected[][20] = { %s };
static int check(Packet *p) {
    for(int i=0;i<96;i++) {
        int values[] = {%s};
        for(int j=0;j<20;j++) if(values[j]!=expected[i][j]) return i+1;
    }
    return 0;
}
int main(void) {
    Packet local[] = { %s };
    return check(saved) || check(local);
}
'''%(',\n'.join(defs),',\n'.join(expected),','.join('p[i]'+x for x in fields),',\n'.join(defs))

invalid=[
    'int x[2][3]={[0][3]=8};',
    'int x[2][3]={[0][-1]=8};',
    'int x[2][3]={[0][1.5]=8};',
    'int x[2][3]={[0].bad=8};',
    'int x[2][3]={[0][2][0]=8};',
    'int x[2][3]={[0][2] 8};',
    'int x[2][3]={[1][2]=8,9};',
    'int x[2][3]={[1]=[0]=8};',
    'struct X{int i;int a[];} x={.a[1]=2};',
    'struct X{int i;struct{int a,b;};} x={.other=1};',
    'int x[]={};',
    'int x={};',
    'int x; int f(void); int *p = f() ? &x : 0;',
    'int f(void){int x;static int *p=1 ? &x : 0;return *p;}',
    'int x; int *p = (int *)(unsigned char)(unsigned long)&x;',
    'int a[3]; int n; int *p = (0 ? 0 : a) + n;',
]
with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/'packets.c').write_text(packets())
    for source in [fixture.with_name('designators.c'),fixture.with_name('static_addresses.c'),'packets.c']:
        run(reference,'-std=c17','-pedantic-errors',quiet,source,'-o','ref')
        run(work/'ref')
        for level in ('-O0','-O1'):
            run(compiler,level,'--verify-each','-fintegrated-as',source,'-o','prog')
            run(work/'prog')
    for i,code in enumerate(invalid):
        (work/'invalid.c').write_text(code+'\n')
        (work/'old.o').write_bytes(b'preserve')
        p=subprocess.run([compiler,'-c','invalid.c','-o','old.o'],cwd=work,capture_output=True,timeout=5)
        assert p.returncode==1 and not p.stdout and b'invalid.c:1:' in p.stderr,(i,code,p)
        assert (work/'old.o').read_bytes()==b'preserve'
    print('96 nested records at both levels and storage durations, reference and',
          len(invalid),'diagnostics passed')
