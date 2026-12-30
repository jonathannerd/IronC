"""Boundary and layout checks for local x86-64 branch relaxation."""
from pathlib import Path
import random
import shutil
import struct
import subprocess
import sys
import tempfile

assembler = Path(sys.argv[1]).resolve()
clang = shutil.which("clang")
rng = random.Random(87431)


def run(*cmd):
    result = subprocess.run(cmd, timeout=20, capture_output=True)
    assert not result.returncode and not result.stdout and not result.stderr, result


def section(obj, name):
    data = obj.read_bytes()
    table = struct.unpack_from("<Q", data, 40)[0]
    count, names = struct.unpack_from("<HH", data, 60)
    entries = [struct.unpack_from("<IIQQQQIIQQ",data,table+64*i) for i in range(count)]
    for ent in entries:
        at = entries[names][4] + ent[0]
        if data[at:data.index(b'\0',at)] == name:
            return data[ent[4]:ent[4]+ent[5]]
    raise ValueError((obj,name))


def assemble(src, compare=True):
    global runs
    runs += 1
    asm = work/f"{runs}.s"
    asm.write_text(".text\n"+src)
    ours = asm.with_suffix(".o")
    run(assembler, asm, "-o", ours)
    code = section(ours,b".text")
    if clang and compare:
        ref = work/f"ref{runs}.o"
        run(clang,"--target=x86_64-linux-gnu","-c",asm,"-o",ref)
        expected = section(ref,b".text")
        assert code == expected, (src[:500],len(code),len(expected))
    return code, ours


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    runs = 0
    for op,short,near in [("jmp",b"\xeb",b"\xe9"),("jne",b"\x75",b"\x0f\x85")]:
        for n in [0,1,126,127,128,129]:
            code,_ = assemble(f"{op} target\n.zero {n}\ntarget:\nret\n")
            want = short+bytes([n]) if n<=127 else near+struct.pack("<i",n)
            assert code == want + bytes(n) + b"\xc3"
            code,_ = assemble(f"target:\n.zero {n}\n{op} target\n")
            want = short+bytes([256-n-2]) if n<=126 else near+struct.pack("<i",-n-len(near)-4)
            assert code == bytes(n)+want
    # With both jumps short the first covers 127 bytes. Expanding the
    # second increases that to 130, forcing another iteration.
    code,_=assemble("jne A\njmp B\n.zero 125\nA:\n.zero 10\nB:\nret\n")
    assert code[:2]==b"\x0f\x85" and code[6]==0xe9
    code,_=assemble("jmp dst\n.balign 16\ndst:\nret\n",compare=False)
    assert len(code)==17 and code[16]==0xc3 and struct.unpack_from("<i",code,1)[0]==11
    # A call and address after a newly shortened local branch must keep
    # their relocation fields at the new offsets. Check the symbol as well.
    code,obj=assemble("jmp ok\nret\nok:\n.globl entry\nentry:\ncall external\n"
                      "leaq global(%rip), %rax\nret\n")
    rel=section(obj,b".rela.text")
    assert [struct.unpack_from("<Q",rel,j)[0] for j in range(0,len(rel),24)]==[4,11]
    st=section(obj,b".symtab")
    names=section(obj,b".strtab")
    symbols={names[n:names.index(b'\0',n)]:v for n,_,_,_,v,_ in struct.iter_unpack("<IBBHQQ",st)}
    assert symbols[b"entry"]==3
    # A branch target is fully resolved. An address in a different
    # section still needs an entry and the relocation must point to it.
    code,obj=assemble("jmp .Lskip\nret\n.Lskip:\n.Laddr:\nret\n.data\n.quad .Laddr\n",compare=False)
    names=section(obj,b".strtab")
    st=section(obj,b".symtab")
    assert b".Lskip" not in names
    off,kind,index,addend=struct.unpack("<QIIq",section(obj,b".rela.data"))
    n,_,_,sec,value,_=struct.unpack_from("<IBBHQQ",st,index*24)
    assert names[n:names.index(b'\0',n)]==b".Laddr" and (off,kind,addend,sec,value)==(0,1,0,1,3)
    if clang:
        for _ in range(16):
            src=""
            for j in range(200):
                dest=rng.randint(max(0,j-18), min(j+18,200))
                op=rng.choice(["jmp","jne","jle","ja","jge","je","jb","js"])
                src+=f"t{j}:\n{op} t{dest}\n.zero {rng.randrange(20)}\n"
            assemble(src+"t200:\nret\n")
    print(runs, "branch layouts passed including signed limits, cascading growth and relocated calls")
