"""Test static ELF TLS with two encoders, mixed C objects and independent linkers."""
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
cc = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/"ironc"
target = "--target=x86_64-linux-gnu"
if platform.system()=="Linux" and platform.machine()=="x86_64":
    prefix=[]
elif shutil.which("qemu-x86_64"):
    prefix=["qemu-x86_64"]
elif (root/"build/emulator/unicorn").is_dir():
    prefix=[sys.executable,root/"scripts/elf_runner.py"]
else:
    sys.exit(77)
linkers=[build/"iron-ld"]
lld=shutil.which("ld.lld")
if not lld and platform.system()=="Darwin":
    ndk=sorted(Path.home().glob("Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin/ld.lld"))
    if ndk:
        lld=ndk[-1]
if lld:
    linkers.append(Path(lld))

def run(*args, error=None):
    p=subprocess.run(args,cwd=work,capture_output=True,timeout=30)
    if error:
        assert p.returncode==1 and error in p.stderr and not p.stdout,(args,p)
    else:
        assert (p.returncode,p.stdout,p.stderr)==(0,b'',b''),(args,p)

def execute(path,context=False,pure=False):
    elf=path.read_bytes()
    phoff=struct.unpack_from("<Q",elf,32)[0]
    size,count=struct.unpack_from("<HH",elf,54)
    segments=[struct.unpack_from("<IIQQQQQQ",elf,phoff+i*size) for i in range(count)]
    tls,=[s for s in segments if s[0]==7]
    kind,flags,off,addr,_,filesz,memsz,align=tls
    assert not flags&1 and filesz<=memsz and off+filesz<=len(elf) and addr%align==0,tls
    if pure:
        assert filesz==0 and memsz>=8388611 and align>=16 and len(elf)<65536,tls
    elif context:
        assert filesz==0 and 0<memsz<=128 and align<=16
    else:
        assert 0<filesz<128 and memsz-filesz>=5003 and align>=16,tls
    run(*prefix,path,"one","two")

with tempfile.TemporaryDirectory(dir=build) as folder:
    work=Path(folder)
    run(build/"iron-as",root/"tests/tls_context.s","-o","switch.o")
    count=0
    for opt in ("-O0","-O1"):
        modes={"integrated":[cc,target,"-fintegrated-as","--verify-each"],
               "system":[cc,target,"--verify-each"]}
        if shutil.which("clang"):
            modes["clang"]=["clang",target,"-ffreestanding","-std=c17","-fno-pic",
                            "-ftls-model=local-exec","-fno-stack-protector"]
        pairs=[("integrated","integrated"),("system","system")]
        if "clang" in modes:
            pairs.extend([("clang","integrated"),("integrated","clang")])
        for mode,tools in modes.items():
            for part in ("main","data"):
                run(*tools,opt,"-c",root/"tests"/f"tls_{part}.c","-o",f"{mode}-{part}.o")
        for linker in linkers:
            link=[cc,"--linux-static",f"--ld={linker}"]
            for a,b in pairs:
                path=work/f"{linker.name}-{a}-{b}{opt}"
                flags=[] if a=="system" else ["-fintegrated-as"]
                run(*link,*flags,f"{a}-main.o",f"{b}-data.o","-o",path)
                execute(path)
                count+=1
            path=work/f"context-{linker.name}{opt}"
            run(*link,"-fintegrated-as","--verify-each",opt,root/"tests/tls_context.c",
                "switch.o","-o",path)
            execute(path,True)
            count+=1
        print(opt, len(pairs)*len(linkers),"TLS programs and",len(linkers),"context switches passed")
    # Exercise all-zero PT_TLS with no initialized thread bytes at all.
    (work/"tail.c").write_text("""
_Thread_local _Alignas(16) volatile unsigned char space[8388611];
int main(void) {
    if ((unsigned long)space % 16 || space[0] || space[8388610]) return 1;
    for (int i=0; i<8388611; i+=4096) if (space[i]) return 2;
    space[8388610]=42;
    return space[8388610]!=42;
}
""")
    run(build/"iron-as",root/"runtime/start.s","-o","start.o")
    pure=0
    for opt in ("-O0","-O1"):
        for mode,tools in modes.items():
            run(*tools,opt,"-c","tail.c","-o","tail.o")
            assert (work/"tail.o").stat().st_size<8192
            for linker in linkers:
                path=work/f"tail-{linker.name}-{mode}{opt}"
                run(linker,"start.o","tail.o","-o",path)
                execute(path,pure=True)
                pure+=1
    for op in (".byte 1",".quad trash","ret",".zero -1",".zero 100000000\n.zero 1"):
        (work/"bad.s").write_text('.section .tbss,"awT",@nobits\ntrash:\n'+op+'\n')
        (work/"keep").write_bytes(b"preserved")
        run(build/"iron-as","bad.s","-o","keep",error=b"bad.s:")
        assert (work/"keep").read_bytes()==b"preserved"
    print(pure, "zero-file-size TLS runs and five rejected directives passed")
    # A TLS definition cannot satisfy an ordinary data reference or vice versa.
    for i,(declaration,definition) in enumerate([("extern int", "_Thread_local int"),
                                               ("extern _Thread_local int","int")]):
        (work/"use.c").write_text(declaration+" x; int main(void){return x;}")
        (work/"def.c").write_text(definition+" x=5;")
        keep=work/"keep"
        keep.write_bytes(b"preserved")
        run(cc,"--linux-static",f"--ld={linkers[0]}","-fintegrated-as","use.c","def.c",
            "-o",keep,error=b"incompatible TLS relocation")
        assert keep.read_bytes()==b"preserved"
    print(count,"ELF executions and two cross-file storage mismatch rejections passed")
