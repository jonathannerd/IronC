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
    assignments.append(f'[{index}]={expr}')
expected=[(i*8,v*4) for i,v in sorted(values.items()) if v is not None]
src='extern int data[32];\nint *slots[%d]={\n'%count+',\n'.join(assignments)+'\n};\n'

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
