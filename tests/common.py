"""ELF common symbols, merging, definition precedence and zero-fill layout."""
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
assembler,ld = build/'iron-as',build/'iron-ld'
target = '--target=x86_64-linux-gnu'
clang = shutil.which('clang')
lld = shutil.which('ld.lld')
if not lld and platform.system()=='Darwin':
    ndk=sorted(Path.home().glob('Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin/ld.lld'))
    if ndk:
        lld=ndk[-1]
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix=[]
elif shutil.which('qemu-x86_64'):
    prefix=[shutil.which('qemu-x86_64')]
elif (root/'build/emulator/unicorn').is_dir():
    prefix=[sys.executable,root/'scripts/elf_runner.py']
else:
    sys.exit(77)

def run(*cmd,status=0):
    p=subprocess.run(cmd,cwd=work,capture_output=True,timeout=35)
    assert p.returncode==status and not p.stdout and bool(p.stderr)==(status==1),(cmd,p)

def commons(path):
    obj=path.read_bytes()
    sh=struct.unpack_from('<Q',obj,40)[0]
    count=struct.unpack_from('<H',obj,60)[0]
    sections=[struct.unpack_from('<IIQQQQIIQQ',obj,sh+i*64) for i in range(count)]
    result={}
    for _,kind,_,_,off,size,strings,*rest in sections:
        if kind!=2:
            continue
        for p in range(off,off+size,24):
            name,info,other,index,align,n=struct.unpack_from('<IBBHQQ',obj,p)
            if index!=0xfff2:
                continue
            assert (info,other)==(17,0)
            a=sections[strings][4]+name
            result[obj[a:obj.index(b'\0',a)].decode()]=(align,n,p)
    return result

def rejected(*cmd):
    old=work/'keep'
    old.write_bytes(b'preserve')
    run(*cmd,'-o',old,status=1)
    assert old.read_bytes()==b'preserve'

def execute(linker,*objects,want=42):
    global runs
    exe=work/f'exe{runs}'
    run(linker,'start.o',*objects,'-o',exe)
    assert exe.stat().st_size < 32768
    run(*prefix,exe,status=want)
    runs+=1

runs=0
with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    run(assembler,root/'runtime/start.s','-o','start.o')
    linkers=[ld]+([lld] if lld else [])
    (work/'peer.c').write_text('int tentative; _Alignas(16) unsigned char shared[65537];\n'
                               'int *other(void){return &tentative;}\n')
    (work/'strong.c').write_text('int tentative=12;\n')
    (work/'reader.c').write_text('extern int *other(void); extern int tentative;\n'
        'extern unsigned char shared[]; int *p=&tentative; int main(void){\n'
        'if ((unsigned long)shared%256 || *p || *other() || shared[65536])return 3;\n'
        'shared[65536]=17; *other()=25; return shared[65536]+*p;}\n')
    (work/'weak.s').write_text('.data\n.weak tentative\ntentative:\n.quad 99\n')
    (work/'high.s').write_text('.comm shared,8,256\n.comm plain,12\n')
    run(assembler,'weak.s','-o','weak.o')
    run(assembler,'high.s','-o','high.o')
    assert commons(work/'high.o')['plain'][:2]==(1,12)
    for level in ('-O0','-O1'):
        opts=[cc,target,level,'-fintegrated-as','--verify-each']
        unit=root/'tests/common.c'
        run(*opts,'-fno-common','-fcommon','-c',unit,'-o','unit.o')
        syms=commons(work/'unit.o')
        assert {k:v[:2] for k,v in syms.items()}=={'shared':(16,65537),'tentative':(4,4)},syms
        run(*opts,'-fcommon','-S',unit,'-o','unit.s')
        run(assembler,'unit.s','-o','again.o')
        assert (work/'unit.o').read_bytes()==(work/'again.o').read_bytes()
        run(*opts,'-fcommon','-fno-common','-c',unit,'-o','regular.o')
        assert not commons(work/'regular.o')
        run(*opts,'-c','reader.c','-o','reader.o')
        run(*opts,'-fcommon','-c','strong.c','-o','strong.o')
        run(*opts,'-fcommon','-c','peer.c','-o','peer.o')
        run(ld,'--archive','peer.o','-o','peer.a')
        peers=['peer.o','peer.a']
        if clang:
            run(clang,target,level,'-ffreestanding','-fPIC','-fcommon','-c','peer.c','-o','sys.o')
            peers.append('sys.o')
        for linker in linkers:
            execute(linker,'unit.o')
            execute(linker,'unit.o','peer.o')
            execute(linker,'unit.o','strong.o',want=2)
            execute(linker,'strong.o','unit.o',want=2)
            for peer in peers:
                execute(linker,'reader.o','weak.o',peer,'high.o')
                execute(linker,'reader.o','high.o',peer,'weak.o')
        # Keep COMMON unresolved through two partial links. A regular
        # definition can still override it at the final link.
        for peer in [p for p in peers if p.endswith('.o')]:
            run(ld,'-r','weak.o',peer,'-o','deferred.o')
            run(ld,'-r','reader.o','high.o','deferred.o','-o','merged.o')
            assert commons(work/'merged.o')['shared'][:2]==(256,65537)
            for linker in linkers:
                execute(linker,'merged.o')
                execute(linker,'strong.o','merged.o',want=3)
        run(ld,'-r','unit.o','peer.o','-o','tls.o')
        for linker in linkers:
            execute(linker,'tls.o')
        rejected(ld,'start.o','regular.o','strong.o')
    # Validate alignment and size in external objects even if the directive
    # parser would have caught the error in IronC-generated assembly.
    for offset,fmt,value in [(8,'Q',3),(8,'Q',8192),(16,'Q',100000001),(4,'B',0x16),(4,'B',1)]:
        data=bytearray((work/'unit.o').read_bytes())
        struct.pack_into('<'+fmt,data,syms['shared'][2]+offset,value)
        (work/'bad.o').write_bytes(data)
        rejected(ld,'start.o','bad.o')
    bad=['.comm a,-1,4','.comm a,1,3','.comm a,1,0','.comm a,1,8192',
         '.comm a,1,4\na:', 'a:\n.comm a,1,4','.weak a\n.comm a,1,4','.comm a,1,4\n.weak a']
    for source in bad:
        (work/'bad.s').write_text(source+'\n')
        rejected(assembler,'bad.s')
    rejected(assembler,'--macho','high.s')
    print(runs,'executions across',len(linkers),'linkers and',len(peers),
          'peers, 16 preserved-output failures passed')
