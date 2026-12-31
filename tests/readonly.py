"""Check literal locations in both object formats and the static Linux image."""
from pathlib import Path
import platform
import struct
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]).resolve()
cc=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
assembler=build/'iron-as'
ld=build/'iron-ld'
src=root/'tests/readonly.c'

def run(*cmd,status=0):
    p=subprocess.run(cmd,cwd=work,capture_output=True,timeout=45)
    assert p.returncode==status and not p.stdout and bool(p.stderr)==(status==1),(cmd,p)

def data(name):
    return (work/name).read_bytes()

def sections(raw):
    offset=struct.unpack_from('<Q',raw,40)[0]
    count,names=struct.unpack_from('<HH',raw,60)
    rows=[struct.unpack_from('<IIQQQQIIQQ',raw,offset+64*i) for i in range(count)]
    strings=rows[names][4]
    return {raw[strings+r[0]:].split(b'\0',1)[0]:r for r in rows}

def mach(raw):
    assert raw[:4]==b'\xcf\xfa\xed\xfe'
    result={}
    start=32
    for _ in range(struct.unpack_from('<I',raw,16)[0]):
        kind,size=struct.unpack_from('<II',raw,start)
        if kind==25:
            for j in range(struct.unpack_from('<I',raw,start+64)[0]):
                name,seg,addr,n,off,align=struct.unpack_from('<16s16sQQII',raw,start+72+80*j)
                assert not addr%(1<<align)
                result[seg.rstrip(b'\0'),name.rstrip(b'\0')]=raw[off:off+n]
        start+=size
    return result

def contents(ro,rw):
    # At -O0 array initialization also retains the source literal.
    assert b'RO-marker\0' in ro
    if opt=='-O1':
        assert b'RW-marker\0' not in ro
    assert b'RW-marker\0' in rw and b'RO-marker\0' not in rw
    assert b'\x34\x12\0\0\x78\x56\0\0\0\0\0\0' in ro and b'main\0' in ro

def loads(raw):
    start=struct.unpack_from('<Q',raw,32)[0]
    stride,count=struct.unpack_from('<HH',raw,54)
    result={}
    for i in range(count):
        kind,flags,off,addr,_,size=struct.unpack_from('<IIQQQQ',raw,start+stride*i)
        if kind==1:
            assert off%4096==0 and off==addr-0x400000
            if not off:
                assert flags==4 and size==4096
                continue
            assert flags in (4,5,6) and flags not in result
            result[flags]=(addr,raw[off:off+size])
    assert result[5][0]==0x401000
    return result

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    run(assembler,root/'runtime/start.s','-o','start.o')
    for opt in ('-O0','-O1'):
        for flags in ([],['-fintegrated-as']):
            common=[cc,opt,'--verify-each',*flags]
            run(*common,'-DCOUNT',src,'-o','host')
            run(work/'host',status=42)
            if platform.system()=='Darwin':
                run(*common,'-c',src,'-o','host.o')
                sec=mach(data('host.o'))
                contents(sec[b'__TEXT',b'__const'],sec[b'__DATA',b'__data'])
                if flags:
                    run(*common,'-S',src,'-o','host.s')
                    run(assembler,'--macho','host.s','-o','other.o')
                    assert data('host.o')==data('other.o')
            run(*common,'--target=x86_64-linux-gnu','-DWITH_TLS','-c',src,'-o','linux.o')
            raw=data('linux.o')
            sec=sections(raw)
            ro=sec[b'.rodata']
            assert ro[1:3]==(1,2) and ro[8]>=4 and ro[4]%ro[8]==0
            for name in (b'.data',b'.bss',b'.tdata',b'.tbss'):
                assert sec[name][2]&3==3
            def payload(row):
                return raw[row[4]:row[4]+row[5]]
            contents(payload(ro),payload(sec[b'.data']))
            run(ld,'start.o','linux.o','-o','direct')
            run(ld,'-r','linux.o','-o','partial.o')
            run(ld,'start.o','partial.o','-o','second')
            assert data('direct')==data('second')
            image=loads(data('direct'))
            contents(image[4][1],image[6][1])
            assert b'RO-marker' not in image[5][1]
    (work/'rel.s').write_text('''.text
.globl _start
_start:
ret
.data
value:
.byte 99
.section .rodata,"a",@progbits
.balign 128
.globl pointer
pointer:
.quad value
''')
    run(assembler,'rel.s','-o','rel.o')
    sec=sections(data('rel.o'))
    assert sec[b'.rodata'][4]%128==0 and sec[b'.rela.rodata'][5]==24
    run(ld,'rel.o','-o','check')
    image=loads(data('check'))
    assert struct.unpack_from('<Q',image[4][1],0)[0]==image[6][0]
    before=data('check')
    run(ld,'-e','pointer','rel.o','-o','check',status=1)
    assert data('check')==before
    (work/'aligned.s').write_text('''.text
.balign 4096
ret
.data
.balign 512
.byte 1
.section .tdata,"awT",@progbits
.balign 256
.byte 2
.section .rodata
.balign 1024
.byte 3
''')
    run(assembler,'aligned.s','-o','aligned.o')
    sec=sections(data('aligned.o'))
    for name,alignment in [(b'.text',4096),(b'.data',512),(b'.tdata',256),(b'.rodata',1024)]:
        assert sec[name][4]%alignment==0 and sec[name][8]==alignment
    for mode,directive in [([],'.balign 8192'),([],'.section .rodata\nret'),([],'.section __TEXT,__const'),
                           (['--macho'],'.section .rodata')]:
        (work/'bad.s').write_text(directive+'\n')
        before=data('rel.o')
        run(assembler,*mode,'bad.s','-o','rel.o',status=1)
        assert data('rel.o')==before
    print('Four hosted %n runs and four ELF permission and relink checks, aligned relocation, four file alignments and four rejections passed')
