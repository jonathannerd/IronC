"""Validate the standalone tools, failed-output safety and self-built partners."""
from pathlib import Path
import json
import struct
import subprocess
import sys
import tempfile
build=Path(sys.argv[1]).resolve()
root=Path(__file__).resolve().parents[1]
cc=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
def run(*args,error=None):
    r=subprocess.run(args,cwd=wd,timeout=45,capture_output=True)
    if error:
        assert r.returncode==1 and error in r.stderr and not r.stdout,(args,r)
        assert (wd/'keep').read_bytes()==b'original'
        assert not list(wd.glob('keep.*'))
    else:
        assert (r.returncode,r.stdout,r.stderr)==(0,b'',b''),(args,r)

with tempfile.TemporaryDirectory() as tmp:
    wd=Path(tmp)
    (wd/'keep').write_bytes(b'original')
    commands=json.loads((build/'compile_commands.json').read_text())
    for tool in ('iron-as','iron-ld'):
        files=[row['file'] for row in commands if 'CMakeFiles/'+tool+'.dir/' in row['command']]
        assert files
        run(cc,'-fintegrated-as','--verify-each','-O1',*files,'-o',wd/tool)
    run(cc,'-fintegrated-as','--target=x86_64-linux-gnu','-O1','-c',
        root/'acceptance/03_memory/queens.c','-o','main.o')
    (wd/'invalid.s').write_text('.text\nunknown %rax, %r8\n')
    (wd/'duplicate.s').write_text('.text\nname:\nname:\n')
    (wd/'wrongwidth.s').write_text('.text\nlock cmpxchgb %ecx, (%rax)\n')
    (wd/'register.s').write_text('.text\nlock xaddw %cx, %ax\n')
    (wd/'cmp16.s').write_text('.text\nlock cmpxchg16b %rax\n')
    (wd/'pop.s').write_text('.text\npopq %ebx\n')
    (wd/'quote.s').write_text('.text\n"unterminated:\n')
    (wd/'empty.s').write_text('.data\n.globl ""\n')
    (wd/'broken.o').write_bytes(b'bad file')
    (wd/'truncated.o').write_bytes((wd/'main.o').read_bytes()[:80])
    for folder in (build,wd):
        assembler=folder/'iron-as'
        linker=folder/'iron-ld'
        for args in ('$2147483648, %rax','$-2147483649, %r9','$8, %eax','$8, (%r9)'):
            (wd/'product.s').write_text('.text\nimulq '+args+'\n')
            run(assembler,'product.s','-o','keep',error=b'invalid immediate multiply')
        run(assembler,root/'runtime/start.s','-o','start.o')
        for address,error in [('(%rax,%rsp,2)',b'index register'),('(%r12,%eax,4)',b'index register'),
                              ('(%rdi,%rcx,3)',b'index scale'), ('(,%r10,0)',b'index scale'),
                              ('()',b'base or index'),('(%ebp,%rcx)',b'base register')]:
            (wd/'address.s').write_text('.text\nleaq '+address+', %rax\n')
            run(assembler,'address.s','-o','keep',error=error)
        run(assembler,'invalid.s','-o','keep',error=b'opcode')
        run(assembler,'duplicate.s','-o','keep',error=b'duplicate')
        run(assembler,'wrongwidth.s','-o','keep',error=b'width mismatch')
        run(assembler,'register.s','-o','keep',error=b'memory destination')
        run(assembler,'cmp16.s','-o','keep',error=b'memory destination')
        run(assembler,'pop.s','-o','keep',error=b'64-bit register')
        run(assembler,'quote.s','-o','keep',error=b'quoted symbol')
        run(assembler,'empty.s','-o','keep',error=b'quoted symbol')
        run(linker,'broken.o','-o','keep',error=b'invalid object')
        run(linker,'truncated.o','-o','keep',error=b'invalid ELF range')
        run(linker,'start.o','-o','keep',error=b'undefined symbol main')
        run(linker,'start.o','main.o','main.o','-o','keep',error=b'duplicate definition')
        run(linker,'start.o','main.o','-o','queens')
        image=(wd/'queens').read_bytes()
        assert image[:6]==b'\x7fELF\2\1' and struct.unpack_from('<Q',image,24)[0]==0x401000
        if folder==build:
            expected=image
            expected_start=(wd/'start.o').read_bytes()
        else:
            assert image==expected and expected_start==(wd/'start.o').read_bytes()
        # A weak reference alone does not extract an archive member. A
        # definition in another object overrides a weak one in either order.
        for name,body in [('probe','.globl _start\n_start:\n ret\n.weak hook\n.data\n.quad hook'),
                          ('weak','.weak hook\nhook:\n ret'),
                          ('strong','.globl hook\nhook:\n ud2')]:
            (wd/(name+'.s')).write_text('.text\n'+body+'\n')
            run(assembler,name+'.s','-o',name+'.o')
        run(linker,'--archive','strong.o','-o','hooks.a')
        for parts,opcode in [(('hooks.a',),None),(('weak.o',),b'\xc3'),
                             (('weak.o','strong.o'),b'\x0f\x0b'),(('strong.o','weak.o'),b'\x0f\x0b')]:
            run(linker,'probe.o',*parts,'-o','probe')
            data=(wd/'probe').read_bytes()
            address=struct.unpack_from('<Q',data,8192)[0]
            if opcode is None:
                assert address==0
            else:
                assert address>0x401000 and data.startswith(opcode,address-0x400000)
        # Reversed dependency and an unused member with an unresolved external.
        for name,body in [('main2','int foo(void); int main(void){return foo();}'),
                          ('foo','int bar(void); int foo(void){return bar()+2;}'),
                          ('bar','int bar(void){return 40;}'),
                          ('extra','int absent(void);int extra(void){return absent();}')]:
            (wd/(name+'.c')).write_text(body)
            run(cc,'--target=x86_64-linux-gnu','-fintegrated-as','-c',name+'.c','-o',name+'.o')
        run(linker,'--archive','bar.o','extra.o','foo.o','-o','lib.a')
        run(linker,'start.o','main2.o','lib.a','-o','archive')
        run(linker,'start.o','main2.o','foo.o','bar.o','-o','direct')
        assert (wd/'direct').read_bytes()==(wd/'archive').read_bytes()
        run(linker,'start.o','lib.a','main2.o','-o','keep',error=b'undefined symbol foo')
        run(linker,'-r','main2.o','foo.o','-o','pending.o')
        run(linker,'pending.o','start.o','-o','keep',error=b'undefined symbol bar')
        run(linker,'-r','pending.o','bar.o','-o','combined.o')
        run(linker,'start.o','combined.o','-o','twice')
        assert (wd/'twice').read_bytes()==(wd/'direct').read_bytes()
        run(linker,'-r','bar.o','bar.o','-o','keep',error=b'duplicate definition')
        run(linker,'-r','lib.a','-o','keep',error=b'expected x86-64 ELF')
        run(linker,'-r','-e','foo','foo.o','-o','keep',error=b'cannot be combined')
        run(linker,'--archive','-r','foo.o','-o','keep',error=b'cannot be combined')
        # The original assembler puts .rela.text at section index three.
        obj = (wd/'foo.o').read_bytes()
        sh = struct.unpack_from('<Q',obj,40)[0]
        rela = struct.unpack_from('<Q',obj,sh+3*64+24)[0]
        for off,value,message in [(rela+12,0xffffffff,b'partial link relocation'),
                                  (sh+64,0xffffffff,b'invalid section metadata'),
                                  (sh+3*64+40,1,b'relocation metadata')]:
            data=bytearray(obj)
            struct.pack_into('<I',data,off,value)
            (wd/'changed.o').write_bytes(data)
            run(linker,'-r','changed.o','-o','keep',error=message)
        if folder==build:
            partial=(wd/'combined.o').read_bytes()
        else:
            assert partial==(wd/'combined.o').read_bytes()
        if folder==build:
            archive=(wd/'lib.a').read_bytes()
        else:
            assert archive==(wd/'lib.a').read_bytes()
    print('Host and IronC-built tools: 54 clean rejections, identical partial links, archives, startup objects and Linux executables')
