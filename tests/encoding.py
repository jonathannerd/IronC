"""Cross-check code emitted from the same assembly by two independent encoders."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else root/'build'
cc=build/'ironc'
def run(*cmd):
    r=subprocess.run(cmd,capture_output=True,timeout=45)
    if r.returncode or r.stderr:
        raise RuntimeError((cmd,r.returncode,r.stderr[:1000]))
    return r.stdout
if sys.platform=='darwin':
    dump=run('xcrun','-f','llvm-objdump').decode().strip()
else:
    dump=shutil.which('llvm-objdump')
if not dump or not shutil.which('clang'):
    print('BLOCKED: requires llvm-objdump and clang')
    sys.exit(77)

def instructions(path):
    disasm=run(dump,'--no-show-raw-insn','-d',path).decode()
    rows=[]
    for line in disasm.splitlines():
        m=re.match(r'\s*([0-9a-f]+):\s+([^#]+)',line)
        if m:
            text=' '.join(m[2].split())
            assert '<unknown>' not in text,(path,text)
            rows.append((int(m[1],16),text))
    addrs={pc:n for n,(pc,_) in enumerate(rows)}
    for idx,(pc,text) in enumerate(rows):
        # Assembler relaxation legitimately changes offsets and jump lengths.
        m=re.match(r'(j\w+|callq?) (0x[0-9a-f]+)',text)
        if m:
            text=m[1]+' -> '+str(addrs[int(m[2],16)])
        rip=re.search(r'(-?0x[0-9a-f]+)\(%rip\)',text)
        if rip and int(rip[1],16):
            target=rows[idx+1][0]+int(rip[1],16)
            text=text.replace(rip[1],f'@instruction{addrs[target]}')
        text=re.sub(r"^(sh[lr][lq]|sarq) \$0x1, ",r"\1 ",text)
        yield text
def compare(task):
    n,(source,flags)=task
    with tempfile.TemporaryDirectory() as d:
        d=Path(d)
        asm=d/'unit.s'
        our=d/'ours.o'
        other=d/'clang.o'
        if source.suffix=='.s':
            asm=source
        else:
            run(cc,'--target=x86_64-linux-gnu',*flags,'-S',source,'-o',asm)
        run(build/'iron-as',asm,'-o',our)
        run('clang','--target=x86_64-linux-gnu','-x','assembler','-c',asm,'-o',other)
        a=list(instructions(our))
        b=list(instructions(other))
        if a!=b:
            for index,(x,y) in enumerate(zip(a,b)):
                if x!=y: raise RuntimeError((source,flags,index,x,y))
            raise RuntimeError((source,len(a),len(b)))
        assert a
        if source.stem=='start':
            # With direct calls the disassembler displays the PC following
            # the instruction until link time. Verify the actual destination too.
            for obj in (our,other):
                rel=run(dump,'-r',obj)
                assert re.findall(rb'R_X86_64_PLT32\s+(\S+)',rel)==[b'main-0x4'],rel
                assert re.findall(rb'R_X86_64_PC32\s+(\S+)',rel)==[
                    b'__iron_environ-0x4',b'__iron_run_handlers-0x4',b'__iron_flush_streams-0x4'],rel
        if source.stem=='dispatch':
            rel=run(dump,'-r',our)
            assert rel.count(b'R_X86_64_64')==2 and b'square' in rel and b'step' in rel
        if source.parent.name=='03_memory' and source.stem=='string':
            rel=run(dump,'-r',our)
            assert b'R_X86_64_GOTPCREL' in rel and b'puts' in rel
        return len(a)
cases=[(root/'tests/immediates.s',[]),(root/'tests/indexed.s',[]),(root/'tests/tls_context.s',[]),(root/'tests/x87.s',[]),(root/'runtime/memory.s',[]),(root/'runtime/linux.s',[]),(root/'runtime/start.s',[])]
for level in ('-O0','-O1'):
    for unit in ('atomic_pair','pair_caller','pair_callee'):
        cases.append((root/'tests'/(unit+'.c'),[level,'-mcx16']))
for row in json.loads((build/'compile_commands.json').read_text()):
    if 'CMakeFiles/ironc.dir/' in row['command']:
        flags=[a for a in shlex.split(row['command']) if a.startswith(('-D','-I'))]
        cases.append((Path(row['file']),['-O1',*flags]))
for f in sorted((root/'acceptance').glob('*/*.c'))+list((root/'runtime').glob('*.c'))+list((root/'tests').glob('abi*.c'))+[root/'tests/signed_division.c',root/'tests/conversion.c',root/'tests/atomic.c',root/'tests/atomic_widths.c',root/'tests/atomic_records.c',root/'tests/atomic_real.c',root/'tests/noreturn.c',root/'tests/vla.c',root/'tests/extended.c',root/'tests/complex.c',root/'tests/identifiers.c',root/'tests/tls_main.c',root/'tests/tls_data.c']:
    if f.stem not in ('bad_break','missing_semi','unknown_name','const_write'):
        cases.extend([(f,['-O0']),(f,['-O1'])])
with ThreadPoolExecutor(max_workers=3) as pool:
    n=sum(pool.map(compare,enumerate(cases)))
print(f'{n} decoded instructions and branch destinations matched across {len(cases)} objects')
