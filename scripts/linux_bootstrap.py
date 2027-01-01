"""Rebuild IronC, iron-as, iron-ld and libiron inside emulated Linux x86-64.

Stage 1 is cross-built by the hosted binaries. All following object, assembly,
archive and link steps execute the preceding ELF tools with in-memory files.
"""
from pathlib import Path
from hashlib import sha256
from itertools import product
import json
import shlex
import subprocess
import sys
import tempfile
import time
from elf_runner import emulate
from runtime_sources import runtime_sources, runtime_flags
from virtual_files import VirtualFiles, guest

root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1] if len(sys.argv)>1 else 'build').resolve()
dest=Path(tempfile.mkdtemp(prefix='elf-bootstrap-',dir=build))
print(dest,flush=True)
log=(dest/'commands.log').open('w')
manifest=json.loads((build/'compile_commands.json').read_text())
tools={}
flags={}
for tool in ('ironc','iron-as','iron-ld'):
    tools[tool]=[]
    for entry in manifest:
        if f'CMakeFiles/{tool}.dir/' not in entry['command']: continue
        path=Path(entry['file']).relative_to(root).as_posix()
        tools[tool].append(Path(path).stem+'.o')
        options=[a for a in shlex.split(entry['command']) if a.startswith(('-I','-D'))]
        # Use a reproducible target path inside the guest filesystem.
        options=['-DIRON_HEADERS="include"' if a.startswith('-DIRON_HEADERS=') else a for a in options]
        if tool=='ironc': options.append('-DIRON_COMPILE_ONLY')
        flags.setdefault(path,options)
    assert tools[tool]
for name in runtime_sources:
    flags['runtime/'+name+'.c']=runtime_flags(name)
headers={p.relative_to(root).as_posix():p.read_bytes()
         for directory in ('src','include','runtime') for p in (root/directory).rglob('*.h')}
assembly={'start.o':'runtime/start.s','system.o':'runtime/linux.s','memory.o':'runtime/memory.s'}
lib=['system.o','memory.o']+[name+'.o' for name in runtime_sources]
options=['--target=x86_64-linux-gnu','-O1','--verify-each','-fintegrated-as']
assert len({Path(p).stem for p in flags})==len(flags)

cases=[('tests/scale.c',0,b''), ('tests/va_postfix.c',0,b''), ('tests/vm_expression.c',0,b''),
       ('tests/phase.c',0,b''), ('tests/generic_math.c',0,b''), ('tests/roots.c',0,b''),
       ('tests/adjacent.c',0,b''), ('tests/language_modes.c',0,b''),
       ('tests/wide_file_format.c',0,b'[42]\n'), ('tests/wide_streams.c',0,b''), ('tests/static_addresses.c',0,b''),
       ('tests/constant_limits.c',0,b''), ('tests/hyperbolic.c',0,b''),
       ('tests/array_qualifiers.c',0,b''), ('tests/signed_division.c',0,b''),
       ('tests/readonly.c',42,b''),('tests/wide_format.c',0,b''), ('tests/wide_output.c',0,b''),
           ('tests/wide_input.c',0,b''), ('tests/wide_numbers.c',0,b''), ('tests/atomic_boolean.c',0,b''),
           ('tests/atomic_operand.c',0,b''), ('tests/atomic_complex.c',0,b''),
           ('acceptance/01_pipeline/answer.c',42,b''),('acceptance/02_control/calls.c',144,b''),
           ('acceptance/05_language/varargs.c',36,b''),('examples/queens.c',0,b'1 0 0 2 10 4 40 92\n'),
           ('tests/runtime.c',0,b'hello\n'),('tests/format.c',0,b'4294967295 00AB test -19\n'),
           ('tests/parallel_copy.c',0,b''), ('tests/parameter_scope.c',0,b''), ('tests/parameter_promotion.c',0,b''),
           ('tests/enums.c',0,b''), ('tests/composite.c',0,b''), ('tests/statement_scope.c',0,b''),
           ('tests/heap.c',0,b'heap ok\n'),('tests/vla.c',0,b''), ('tests/static_vm.c',0,b''), ('tests/extended.c',0,b''), ('tests/complex.c',0,b''), ('tests/characters.c',0,b''),
           ('tests/identifiers.c',0,b''), ('tests/spelling.c',0,b''), ('tests/tls_local.c',0,b''),
           ('tests/byteops.c',0,b''), ('tests/widths.c',0,b''), ('tests/context.c',0,b''), ('tests/atomic_widths.c',0,b''),
           ('tests/atomic_records.c',0,b''), ('tests/atomic_real.c',0,b''), ('tests/noreturn.c',42,b''),
           ('tests/termination.c',42,b'first\nmiddle\nlast\n'), ('tests/atomic_pair.c',0,b''),
           ('tests/sorting.c',0,b''), ('tests/qualifiers.c',0,b''), ('tests/calendar.c',0,b''),
           ('tests/time_format.c',0,b''), ('tests/integer_text.c',0,b''), ('tests/once.c',42,b''), ('tests/rescan.c',0,b''), ('tests/string_ops.c',0,b''), ('tests/wide_class.c',0,b''), ('tests/multibyte.c',0,b''),
           ('tests/update_stream.c',0,b''), ('tests/alignment.c',0,b''),
           ('tests/common.c',42,b''), ('tests/string_pool.c',0,b''), ('tests/compound.c',0,b''), ('tests/designators.c',0,b''), ('tests/overrides.c',0,b''), ('tests/legacy.c',0,b''), ('tests/legacy_bool.c',0,b''), ('tests/zero_storage.c',42,b''), ('tests/private_names.c',42,b''), ('tests/scan.c',0,b''), ('tests/line_stream.c',0,b'one!2\ntail')]
# Use identical source bytes for every generation, even during a long
# bootstrap where a fixture can be edited after the first stage has run.
extra_headers={'tests/once.c':'tests/once.h', 'tests/atomic_pair.c':'tests/pair.h'}
fixtures={path:(root/path).read_bytes() for path,_,_ in cases}
fixtures.update({path:(root/path).read_bytes() for path in extra_headers.values()})

def verify(stage):
    runs=0
    for path,want,output in cases:
        src=root/path
        modes=[('',[])]
        if path in ('tests/language_modes.c','tests/generic_math.c'):
            modes=[('-'+mode,['-std='+mode]+(['-DEXPECT_VERSION='+str(ver)] if path=='tests/language_modes.c' else []))
                   for mode,ver in [('c99',199901),('c11',201112),('c17',201710)]]
        for (suffix,extra),opt in product(modes,('-O0','-O1')):
            cmd=[opt,*extra,'--verify-each','-c',path,'-o','test.o']
            inputs={**headers,path:fixtures[path]}
            if path in ('tests/hyperbolic.c','tests/adjacent.c','tests/roots.c','tests/scale.c'):
                cmd.insert(0,'-DTEST_ERRNO')
            if path=='tests/multibyte.c':
                cmd.insert(0,'-DTEST_UCHAR')
            if path=='tests/atomic_complex.c':
                cmd[0:0]=['-mcx16','-DWIDE']
            if path=='tests/wide_input.c':
                cmd.insert(0,'-DTEST_WIDE_INPUT')
            if path=='tests/wide_output.c':
                cmd.insert(0,'-DTEST_WIDE_OUTPUT')
            if path in ('tests/wide_format.c','tests/wide_numbers.c','tests/wide_streams.c','tests/wide_file_format.c'):
                cmd.insert(0,'-DTEST_ASCII')
            if path=='tests/readonly.c':
                cmd[0:0]=['-DWITH_TLS','-DCOUNT']
            if path=='tests/wide_class.c':
                cmd.insert(0,'-DTARGET_ASCII')
            if path=='tests/common.c':
                cmd.insert(0,'-fcommon')
            if path in extra_headers:
                name=extra_headers[path]
                inputs[name]=fixtures[name]
            if path=='tests/atomic_pair.c':
                cmd.insert(0,'-mcx16')
            print(stage.name,'ironc',shlex.join(cmd),file=log,flush=True)
            obj=guest(stage/'ironc',cmd,inputs,'test.o')
            files={n:(stage/n).read_bytes() for n in ('start.o','libiron.a')}
            files['test.o']=obj
            cmd=['start.o','test.o','libiron.a','-o','test']
            print(stage.name,'iron-ld',shlex.join(cmd),file=log,flush=True)
            data=guest(stage/'iron-ld',cmd,files,'test')
            path_out=stage/(src.stem+suffix+opt)
            path_out.write_bytes(data)
            fs=VirtualFiles({})
            rc=emulate(path_out,[path_out.name],fs=fs)
            expected_error = b"err\nmore" if path=="tests/line_stream.c" else b""
            assert (rc,fs.stdout,fs.stderr)==(want,output,expected_error),(src,suffix,opt,rc,fs.stdout,fs.stderr)
            runs+=1
    fs=VirtualFiles({'bad.c':b'int main(void){return 8}', 'unit.o':b'preserved'})
    rc=emulate(stage/'ironc',['ironc','-c','bad.c','-o','unit.o'],fs=fs)
    assert rc==1 and b'bad.c:1:' in fs.stderr and fs.files['/work/unit.o']==b'preserved'
    assert not fs.fd and not fs.dirs and len(fs.files)==2 and not fs.stdout
    print(stage.name,runs,'guest compile/link/run checks and one rejection passed',flush=True)

# Capture inputs once so later guest stages can never read a different
# revision during a long-running bootstrap. The hosted stage uses the
# original paths, checked against the snapshot before the first guest run.
sources={p:(root/p).read_bytes() for p in [*flags,*assembly.values()]}
prev=None
for index in range(1,4):
    stage=dest/f'stage{index}'
    stage.mkdir()
    def make(tool,args,out,inputs):
        args=[*args,'-o',out]
        print(stage.name,tool,shlex.join(args),file=log,flush=True)
        target=stage/out
        if prev is None:
            command=[build/tool,*[str(stage/a) if a in inputs and (stage/a).exists() else a for a in args[:-1]],target]
            p=subprocess.run(command,cwd=root,capture_output=True,timeout=60)
            if p.returncode or p.stdout or p.stderr:
                raise RuntimeError((command,p))
        else:
            data=guest(prev/tool,args,inputs,out)
            target.write_bytes(data)
            if out in tools: target.chmod(0o755)
            if data!=(prev/out).read_bytes():
                raise RuntimeError(f'first binary difference: {target}')
        assert target.stat().st_size
    for path,extra in flags.items():
        start=time.monotonic()
        inputs={**headers,path:sources[path]}
        make('ironc',[*options,*extra,'-c',path],Path(path).stem+'.o',inputs)
        print(stage.name,path,'ok',f'{time.monotonic()-start:.2f}s',flush=True)
    for obj,path in assembly.items():
        make('iron-as',[path],obj,{path:sources[path]})
    if prev is None:
        for path,data in {**headers,**sources}.items():
            if (root/path).read_bytes()!=data:
                raise RuntimeError(f'input changed while building stage 1: {path}')
    make('iron-ld',['--archive',*lib],'libiron.a',{n:(stage/n).read_bytes() for n in lib})
    for tool,objs in tools.items():
        inputs=['start.o',*objs,'libiron.a']
        make('iron-ld',inputs,tool,{n:(stage/n).read_bytes() for n in inputs})
        combined = tool+'.r.o'
        make('iron-ld',['-r',*objs],combined,{n:(stage/n).read_bytes() for n in objs})
        parts=['start.o',combined,'libiron.a']
        make('iron-ld',parts,tool+'.relinked',{n:(stage/n).read_bytes() for n in parts})
        assert (stage/tool).read_bytes()==(stage/(tool+'.relinked')).read_bytes(),(stage,tool)
    print(stage.name,'three partial links matched direct executables',flush=True)
    print(stage.name,len(tools['ironc']),'compiler units,',len(flags),'total C units,',
          sha256((stage/'ironc').read_bytes()).hexdigest(),flush=True)
    verify(stage)
    prev=stage
print('All three stages identical across C, assembly and partial objects, archive and both links of three tools')
print(dest)
