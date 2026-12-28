"""Run trusted static x86-64 ELF tests on Unicorn. Only write and exit are modeled.

This is an optional CPU emulator test, not a Linux kernel or a C interpreter.
Install the wheel in an isolated build directory. See docs/STATUS.md.
"""
import os
from pathlib import Path
import struct
import sys

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'build/emulator'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_INSN
from unicorn.x86_const import (UC_X86_INS_SYSCALL, UC_X86_REG_RAX, UC_X86_REG_RDI,
                              UC_X86_REG_RSI, UC_X86_REG_RDX, UC_X86_REG_RSP)

def emulate(file, arguments):
    image=file.read_bytes()
    if image[:7]!=b'\x7fELF\x02\x01\x01' or image[16:20]!=b'\x02\0>\0':
        raise ValueError('expected x86-64 ELF executable')
    entry,phoff=struct.unpack_from('<QQ',image,24)
    entsize,count=struct.unpack_from('<HH',image,54)
    cpu=Uc(UC_ARCH_X86,UC_MODE_64)
    for j in range(count):
        kind,flags,off,addr,_,size,mem,_=struct.unpack_from('<IIQQQQQQ',image,phoff+j*entsize)
        if kind==3:
            raise ValueError('dynamic ELF unsupported')
        if kind!=1 or not mem:
            continue
        if not size<=mem<=128*1024*1024 or off+size>len(image):
            raise ValueError('invalid segment')
        start=addr & -4096
        limit=(addr+mem+4095)&-4096
        perms=(flags&4)>>2 | (flags&2) | (flags&1)<<2
        cpu.mem_map(start,limit-start,perms)
        cpu.mem_write(addr,image[off:off+size])

    top=0x7fff00000000
    cpu.mem_map(top-0x1000000,0x1000000,3)
    argv=[]
    for arg in arguments:
        data=os.fsencode(arg)+b'\0'
        top-=len(data)
        cpu.mem_write(top,data)
        argv.append(top)
    stack=[len(argv),*argv,0,0,0,0]
    rsp=(top-8*len(stack))&-16
    cpu.mem_write(rsp,struct.pack('<'+'Q'*len(stack),*stack))
    cpu.reg_write(UC_X86_REG_RSP,rsp)
    status=None
    def syscall(uc,_):
        nonlocal status
        number=uc.reg_read(UC_X86_REG_RAX)
        arg=uc.reg_read(UC_X86_REG_RDI)
        if number in (60,231):
            status=arg&255
            uc.emu_stop()
        elif number==1 and arg in (1,2):
            size=uc.reg_read(UC_X86_REG_RDX)
            if size>1048576:
                raise ValueError('oversized test write')
            data=uc.mem_read(uc.reg_read(UC_X86_REG_RSI),size)
            stream=sys.stdout.buffer if arg==1 else sys.stderr.buffer
            stream.write(data)
            uc.reg_write(UC_X86_REG_RAX,size)
        else:
            raise RuntimeError(f'unsupported syscall {number}')
    cpu.hook_add(UC_HOOK_INSN,syscall,None,1,0,UC_X86_INS_SYSCALL)
    cpu.emu_start(entry,0,timeout=12_000_000,count=100_000_000)
    if status is None:
        raise RuntimeError('program did not exit before execution limit')
    return status

if __name__=='__main__':
    sys.exit(emulate(Path(sys.argv[1]),sys.argv[1:]))
