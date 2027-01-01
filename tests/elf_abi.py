"""Linux x86-64 SysV interoperability against freestanding Clang objects."""
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
candidate = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/"ironc"
if platform.system()=="Linux" and platform.machine()=="x86_64":
    prefix=[]
elif shutil.which("qemu-x86_64"):
    prefix=["qemu-x86_64"]
elif (root/"build/emulator/unicorn").is_dir():
    prefix=[sys.executable, root/"scripts/elf_runner.py"]
else:
    sys.exit(77)
if not shutil.which("clang"):
    sys.exit(77)

def run(*cmd):
    r=subprocess.run(cmd,cwd=work,capture_output=True,timeout=30)
    if r.returncode or r.stdout or r.stderr:
        raise RuntimeError((cmd, r.returncode, r.stdout[:400], r.stderr[:1000]))

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    # Keep this test independent of the CTest runtime archive job.
    target="--target=x86_64-linux-gnu"
    run(candidate,target,"-fintegrated-as","-O1","-c",root/"runtime/string.c","-o","memory.o")
    ours=[candidate,target,"-fintegrated-as","--verify-each"]
    theirs=["clang",target,"-ffreestanding","-std=c17"]
    run(*theirs,'-c',root/'tests/complex_product.c','-o','product.o')
    count=0
    for source,prefix_name in [(root/"acceptance/03_memory",""), (root/"tests","abi_"),
                               (root/"tests","pair_"),(root/"tests","legacy"),
                               (root/"tests","enums"),(root/"tests","cfloat"),(root/"tests","cdouble")]:
        features=["-mcx16"] if prefix_name in ("pair_","cdouble") else []
        if features and not prefix and "cx16" not in Path("/proc/cpuinfo").read_text().split():
            print("Skipping CX16 executions on native CPU without CX16")
            continue
        for level in ("-O0","-O1"):
            for role in ("caller","callee"):
                path=source/(prefix_name+role+".c")
                for name,tool in [("IronC",ours),("Clang",theirs)]:
                    options=list(features)
                    if prefix_name in ("cfloat","cdouble"):
                        path=source/"atomic_complex.c"
                        options.append("-D"+role.upper()+"_ONLY")
                        if prefix_name=="cdouble":
                            options.append("-DWIDE")
                    if prefix_name in ("legacy","enums"):
                        path=source/(prefix_name+".c")
                        options.append("-D"+role.upper()+"_ONLY")
                        if name=="Clang" and prefix_name=="legacy":
                            options.append("-Wno-deprecated-non-prototype")
                    run(*tool,level,*options,"-c",path,"-o",f"unit{prefix_name}{level}{name}{role}.o")
            for caller,callee in (("Clang","IronC"),("IronC","Clang")):
                a=f"unit{prefix_name}{level}{caller}caller.o"
                b=f"unit{prefix_name}{level}{callee}callee.o"
                exe=work/f"check{count}"
                run(candidate,"--linux-static",f"--ld={build/'iron-ld'}","-fintegrated-as",
                    a,b,"memory.o","product.o","-o",exe)
                run(*prefix,exe)
                count+=1
    print(count,"mixed Linux ELF runs passed with Clang callers and callees")
