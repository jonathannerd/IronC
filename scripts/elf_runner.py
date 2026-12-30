"""Run trusted static x86-64 ELF tests on Unicorn. Default hooks support write, exit and private anonymous memory. Compiler tests can also supply an in-memory file model.

This is an optional CPU emulator test, not a Linux kernel or a C interpreter.
Install the wheel in an isolated build directory. See docs/STATUS.md.
"""
import os
from pathlib import Path
import struct
import time
import sys

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'build/emulator'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_INSN, UC_QUERY_TIMEOUT
from unicorn.x86_const import (UC_X86_INS_SYSCALL, UC_X86_REG_RAX, UC_X86_REG_RDI,
                              UC_X86_REG_RSI, UC_X86_REG_RDX, UC_X86_REG_RSP, UC_X86_REG_R8,
                              UC_X86_REG_R9, UC_X86_REG_R10, UC_X86_REG_FS_BASE)

# The full LZ4 high-compression test at -O0 exceeds the SQLite cap.
LARGE_FILE_BUDGET = 4_000_000_000

def emulate(file, arguments, budget=100_000_000, fs=None, env=None, large_build=False, stats=None):
    image=file.read_bytes()
    if image[:7]!=b'\x7fELF\x02\x01\x01' or image[16:20]!=b'\x02\0>\0':
        raise ValueError('expected x86-64 ELF executable')
    entry,phoff=struct.unpack_from('<QQ',image,24)
    entsize,count=struct.unpack_from('<HH',image,54)
    cpu=Uc(UC_ARCH_X86,UC_MODE_64)
    phaddr = None
    for j in range(count):
        kind,flags,off,addr,_,size,mem,_=struct.unpack_from('<IIQQQQQQ',image,phoff+j*entsize)
        if kind==3:
            raise ValueError('dynamic ELF unsupported')
        if kind!=1 or not mem:
            continue
        if not size<=mem<=128*1024*1024 or off+size>len(image):
            raise ValueError('invalid segment')
        if off <= phoff and phoff + count*entsize <= off + size:
            phaddr = addr + phoff - off
        start=addr & -4096
        limit=(addr+mem+4095)&-4096
        perms=(flags&4)>>2 | (flags&2) | (flags&1)<<2
        cpu.mem_map(start,limit-start,perms)
        cpu.mem_write(addr,image[off:off+size])

    top=0x7fff00000000
    cpu.mem_map(top-0x1000000,0x1000000,3)
    argv=[]
    # Only explicitly supplied variables enter the virtual process.
    variables=[f"{key}={value}" for key,value in (env or {}).items()]
    for arg in [*arguments,*variables]:
        data=os.fsencode(arg)+b'\0'
        top-=len(data)
        cpu.mem_write(top,data)
        argv.append(top)
    auxv = [3,phaddr,4,entsize,5,count,6,4096] if phaddr is not None else []
    argc=len(arguments)
    stack=[argc,*argv[:argc],0,*argv[argc:],0,*auxv,0,0]
    rsp=(top-8*len(stack))&-16
    cpu.mem_write(rsp,struct.pack('<'+'Q'*len(stack),*stack))
    cpu.reg_write(UC_X86_REG_RSP,rsp)
    status=None
    next_mapping=0x100000000
    mappings={}
    mapped=0
    max_bytes=(640 if large_build else 64)*1024*1024
    actions={}
    def syscall(uc,_):
        nonlocal status,next_mapping,mapped
        number=uc.reg_read(UC_X86_REG_RAX)
        arg=uc.reg_read(UC_X86_REG_RDI)
        if number in (60,231):
            status=arg&255
            uc.emu_stop()
        elif number == 158 and arg == 0x1002:  # arch_prctl(ARCH_SET_FS, base)
            uc.reg_write(UC_X86_REG_FS_BASE, uc.reg_read(UC_X86_REG_RSI))
            uc.reg_write(UC_X86_REG_RAX, 0)
        elif number==13:  # rt_sigaction registration only, no signal delivery
            if arg not in range(1,65) or arg in (9,19) or uc.reg_read(UC_X86_REG_R10)!=8:
                uc.reg_write(UC_X86_REG_RAX,-22)
                return
            src=uc.reg_read(UC_X86_REG_RSI)
            dest=uc.reg_read(UC_X86_REG_RDX)
            previous=actions.get(arg,bytes(32))
            if src:
                action=bytes(uc.mem_read(src,32))
                handler,flags,restorer,mask=struct.unpack("<QQQQ",action)
                if flags!=0x14000000 or mask or not restorer:
                    raise ValueError("unexpected rt_sigaction layout")
                actions[arg]=action
            if dest:
                uc.mem_write(dest,previous)
            uc.reg_write(UC_X86_REG_RAX,0)
        elif number==9:
            size=uc.reg_read(UC_X86_REG_RSI)
            opts=tuple(uc.reg_read(reg) for reg in (UC_X86_REG_RDX,UC_X86_REG_R10,UC_X86_REG_R8,UC_X86_REG_R9))
            if arg or opts!=(3,34,0xffffffffffffffff,0) or size%4096 or not size:
                raise RuntimeError("expected private anonymous RW pages")
            if mapped+size>max_bytes:
                uc.reg_write(UC_X86_REG_RAX, -12)
                return
            uc.mem_map(next_mapping,size,3)
            mappings[next_mapping]=size
            mapped+=size
            if stats is not None:
                stats["maps"]=stats.get("maps",0)+1
                stats["peak_bytes"]=max(mapped,stats.get("peak_bytes",0))
            uc.reg_write(UC_X86_REG_RAX,next_mapping)
            next_mapping+=size+4096
        elif number==11:
            size=uc.reg_read(UC_X86_REG_RSI)
            if mappings.pop(arg,None)!=size:
                raise RuntimeError("unexpected munmap")
            uc.mem_unmap(arg,size)
            mapped-=size
            uc.reg_write(UC_X86_REG_RAX,0)
        elif number == 228:  # CLOCK_REALTIME and CLOCK_PROCESS_CPUTIME_ID
            if arg not in (0, 2):
                uc.reg_write(UC_X86_REG_RAX, -22)
                return
            ns = time.time_ns() if arg == 0 else time.process_time_ns()
            uc.mem_write(uc.reg_read(UC_X86_REG_RSI), struct.pack("<qq", *divmod(ns, 10**9)))
            uc.reg_write(UC_X86_REG_RAX, 0)
        elif fs is not None:
            result=fs.syscall(uc,number,arg,uc.reg_read(UC_X86_REG_RSI),uc.reg_read(UC_X86_REG_RDX))
            uc.reg_write(UC_X86_REG_RAX,result)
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
    # The large SQLite workload retains its instruction cap and gets a
    # separate wall-clock allowance for heavily loaded emulation hosts.
    seconds = 600 if large_build else 90 if fs is not None else 180 if budget > 100_000_000 else 12
    cpu.emu_start(entry,0,timeout=seconds*1_000_000,count=budget)
    if status is None:
        if cpu.query(UC_QUERY_TIMEOUT):
            raise RuntimeError(f'{file.name} timed out after {seconds} seconds')
        raise RuntimeError(f'{file.name} stopped without exit (instruction cap {budget})')
    if stats is not None:
        stats["remaining"]=mapped
    return status

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--large",action="store_true",help="larger bounded workload such as SQLite")
    parser.add_argument("--files",action="store_true",help="enable isolated in-memory temporary files")
    parser.add_argument("binary",type=Path)
    parser.add_argument("args",nargs=argparse.REMAINDER)
    options=parser.parse_args()
    budget=1_500_000_000 if options.large else 100_000_000
    fs=None
    if options.files:
        from virtual_files import VirtualFiles
        fs=VirtualFiles({})
        if options.large:
            budget=LARGE_FILE_BUDGET
    status=emulate(options.binary,[str(options.binary),*options.args],budget,fs=fs)
    if fs is not None:
        sys.stdout.buffer.write(fs.stdout)
        sys.stderr.buffer.write(fs.stderr)
    sys.exit(status)
