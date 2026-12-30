"""Check ELF NOBITS storage across assembler, linker, data and TLS boundaries."""
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
cc = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix=[]
elif shutil.which('qemu-x86_64'):
    prefix=[shutil.which('qemu-x86_64')]
elif (root/'build/emulator/unicorn').is_dir():
    prefix=[sys.executable,root/'scripts/elf_runner.py']
else:
    sys.exit(77)
target='--target=x86_64-linux-gnu'
clang=shutil.which('clang')
lld=shutil.which('ld.lld')
if not lld and platform.system()=='Darwin':
    candidates=sorted(Path.home().glob('Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin/ld.lld'))
    if candidates:
        lld=candidates[-1]

def run(*cmd,status=0):
    p=subprocess.run(cmd,cwd=work,capture_output=True,timeout=35)
    assert (p.returncode,p.stdout)==(status,b''),(cmd,p)
    assert bool(p.stderr)==(status==1),(cmd,p.stderr[:500])

def section(path):
    obj=path.read_bytes()
    assert len(obj)<16384,len(obj)
    sh=struct.unpack_from('<Q',obj,40)[0]
    count,names=struct.unpack_from('<HH',obj,60)
    entries=[struct.unpack_from('<IIQQQQIIQQ',obj,sh+64*i) for i in range(count)]
    for name,kind,flags,_,_,size,_,_,align,_ in entries:
        start=entries[names][4]+name
        if obj[start:obj.index(b'\0',start)]==b'.bss':
            assert kind==8 and flags==3 and align>=16 and size>=8388611+8200
            return size
    raise AssertionError('missing .bss')

def execute(exe,expected,minimum):
    data=exe.read_bytes()
    offset=struct.unpack_from('<Q',data,32)[0]
    size,count=struct.unpack_from('<HH',data,54)
    loads=[struct.unpack_from('<IIQQQQQQ',data,offset+i*size) for i in range(count)]
    assert len(data)<65536 and any(kind==1 and flags==6 and mem-file>=minimum
                                  for kind,flags,_,_,_,file,mem,_ in loads),loads
    run(*prefix,exe,status=expected)

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    assembler,ld=build/'iron-as',build/'iron-ld'
    run(assembler,root/'runtime/start.s','-o','start.o')
    linkers=[ld]+([lld] if lld else [])
    count=0
    for level in ('-O0','-O1'):
        opts=[cc,target,level,'-fintegrated-as','--verify-each']
        unit=root/'tests/zero_storage.c'
        run(*opts,'-c',unit,'-o','unit.o')
        run(*opts,'-S',unit,'-o','unit.s')
        run(assembler,'unit.s','-o','second.o')
        assert (work/'unit.o').read_bytes()==(work/'second.o').read_bytes()
        extent=section(work/'unit.o')
        objects=['unit.o']
        if clang:
            run(clang,target,'-x','assembler','-c','unit.s','-o','sys.o')
            assert section(work/'sys.o')==extent
            objects.append('sys.o')
        for linker in linkers:
            for obj in objects:
                exe=work/f'case{count}'
                run(linker,'start.o',obj,'-o',exe)
                execute(exe,42,extent)
                count+=1
    # A pure zero-fill load segment can have p_filesz exactly zero.
    (work/'only.c').write_text('char bytes[65537]; int main(void){return bytes[65536];}\n')
    run(*opts,'-c','only.c','-o','only.o')
    run(ld,'start.o','only.o','-o','only')
    execute(work/'only',0,65537)
    # Cross-unit GOT and absolute data references, with a large second
    # alignment and a weak unresolved entry. No TLS for this case.
    (work/'peer.c').write_text('extern int shared[]; int *address=shared+9; int put(void){return shared[9]=42;}\n')
    (work/'owner.c').write_text('int shared[9999]; extern int *address; int put(void);\n'
        'extern unsigned char boundary[]; int main(void){if ((unsigned long)boundary%64 || boundary[8192])'
        'return 1; return !*address && put()==42 && shared[9]==42 ? 42 : 2;}\n')
    (work/'boundary.s').write_text('.section .bss,"aw",@nobits\n.balign 64\n.globl boundary\nboundary:\n.zero 8193\n'
        '.data\n.weak optional\n.quad optional\n')
    run(assembler,'boundary.s','-o','boundary.o')
    run(*opts,'-c','owner.c','-o','owner.o')
    partners=[opts]+([[clang,target,'-fPIC','-ffreestanding','-O1']] if clang else [])
    for i,tool in enumerate(partners):
        run(*tool,'-c','peer.c','-o',f'peer{i}.o')
        run(ld,'start.o',f'peer{i}.o','owner.o','boundary.o','-o',f'mixed{i}')
        execute(work/f'mixed{i}',42,9999*4+8193)
    original=b'preserve'
    (work/'keep').write_bytes(original)
    bad=['.byte 1','.quad label','ret','.zero 100000000\n.zero 1','.zero -1']
    for op in bad:
        (work/'bad.s').write_text('.bss\nlabel:\n'+op+'\n')
        run(assembler,'bad.s','-o','keep',status=1)
        assert (work/'keep').read_bytes()==original
    print(count,'TLS+BSS runs, pure BSS,',len(partners),'mixed GOT runs and',len(bad),'diagnostics passed')
