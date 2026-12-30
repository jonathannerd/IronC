"""Cross-assemble all compiler sources and inspect statically linked ELF tests."""
import argparse
import json
from pathlib import Path
import platform
import shlex
import shutil
import struct
import sys
import subprocess
import tempfile

p=argparse.ArgumentParser()
p.add_argument('build',nargs='?',type=Path,default=Path('build'))
p.add_argument('--ld')
p.add_argument('--native-link',action='store_true',help='link with iron-ld and compare memory to LLD')
p.add_argument('--integrated',action='store_true')
args=p.parse_args()
build=args.build.resolve()
cc=build/'ironc'
flags_as=['-fintegrated-as'] if args.integrated else []
root=Path(__file__).resolve().parents[1]
ld=args.ld or shutil.which('ld.lld')
native=platform.system()=='Linux' and platform.machine()=='x86_64'
if not ld and native:
    ld=shutil.which('ld')
if not ld and platform.system()=='Darwin':
    linkers=sorted(Path.home().glob('Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin/ld.lld'))
    if linkers:
        ld=linkers[-1]
if not ld:
    raise SystemExit('BLOCKED: provide --ld /path/to/ld.lld')
def run(*cmd):
    r=subprocess.run(cmd,capture_output=True,cwd=root,timeout=40)
    if r.returncode or r.stderr:
        raise RuntimeError((cmd,r.returncode,r.stderr[:1200]))
    return r.stdout

def inspect(file,kind):
    image=file.read_bytes()
    assert image[:7]==b'\x7fELF\x02\x01\x01'
    header=struct.unpack_from('<HHIQQQIHHHHHH',image,16)
    assert header[:3]==(kind,62,1)
    if kind==2:
        entry,phoff=header[3:5]
        executable=False
        for j in range(header[9]):
            ptype,flags,off,addr,phys,size,mem,align=struct.unpack_from('<IIQQQQQQ',image,phoff+header[8]*j)
            assert ptype!=3, 'unexpected interpreter'
            if ptype==1:
                assert size<=mem and off+size<=len(image) and (flags&3)!=3
                if flags&1 and addr<=entry<addr+size:
                    executable=True
        assert executable, 'entry outside executable segment'

print('ELF linker',ld,flush=True)
folder=Path(tempfile.mkdtemp(dir=build,prefix='linux-'))
objects=[]
for row in json.loads((build/'compile_commands.json').read_text()):
    if 'CMakeFiles/ironc.dir/' not in row['command']:
        continue
    file=Path(row['file'])
    flags=[a for a in shlex.split(row['command']) if a.startswith(('-I','-D'))]
    obj=folder/(file.stem+'.o')
    run(cc,*flags_as,'--target=x86_64-linux-gnu','-O1','--verify-each',*flags,'-c',file,'-o',obj)
    inspect(obj,1)
    objects.append(obj)
assert objects
run(ld,'-r','-m','elf_x86_64',*objects,'-o',folder/'ironc-rel.o')
inspect(folder/'ironc-rel.o',1)
print(len(objects),'compiler ELF objects and combined relocatable passed')
if args.native_link:
    run(build/'iron-ld','-r',*objects,'-o',folder/'combined.o')
    inspect(folder/'combined.o',1)
    run(ld,'-r','-m','elf_x86_64',folder/'combined.o','-o',folder/'roundtrip.o')
    inspect(folder/'roundtrip.o',1)
    print('LLD accepted the combined iron-ld object')
groups={int(x.name[:2]):x for x in (root/'acceptance').glob('[0-9][0-9]_*')}
cases=[(1,'answer',42),(1,'another',117),(2,'arithmetic',0),(2,'calls',144),(2,'loops',120),
       (2,'scopes',100),(2,'short_circuit',7),(3,'pointers',0),(3,'queens',92),(3,'caller callee',0),
       (4,'board main',0),(4,'macros',42),(5,'dispatch',42),(5,'conversions',0),(5,'varargs',36),
       (5,'mixed',0),(6,'effects',0),(6,'fold',217)]
runner=shutil.which('qemu-x86_64')
prefix=[runner] if runner else []
if not runner and (root/'build/emulator/unicorn').is_dir():
    runner='Unicorn CPU emulation with write/exit hooks'
    prefix=[sys.executable,root/'scripts/elf_runner.py']
if args.native_link:
    native_ld=build/'iron-ld'
    if args.integrated:
        run(build/'iron-as',root/'runtime/start.s','-o',folder/'start.o')
    else:
        system=['clang','--target=x86_64-linux-gnu'] if platform.system()=='Darwin' else ['cc']
        run(*system,'-x','assembler','-c',root/'runtime/start.s','-o',folder/'start.o')
    link=native_ld
else:
    link=ld
for mode in ('-O0','-O1'):
    for level,names,status in cases:
        files=[groups[level]/(name+'.c') for name in names.split()]
        path=folder/(names.replace(' ','-')+mode)
        run(cc,*flags_as,'--linux-static',f'--ld={link}',mode,'--verify-each',*files,'-o',path)
        inspect(path,2)
        if args.native_link:
            parts=[folder/'start.o']
            for i,source in enumerate(files):
                obj=folder/f'part{i}.o'
                run(cc,*flags_as,'--target=x86_64-linux-gnu',mode,'--verify-each','-c',source,'-o',obj)
                parts.append(obj)
            run(native_ld,'-r',*parts[1:],'-o',folder/'case.o')
            run(native_ld,parts[0],folder/'case.o','-o',folder/'relinked')
            assert path.read_bytes()==(folder/'relinked').read_bytes(),path
            raw=folder/'expected.bin'
            run(ld,'-m','elf_x86_64','-static','-T',root/'tests/layout.ld',
                '--oformat=binary','--no-relax',*parts,'-o',raw)
            data=raw.read_bytes()
            image=path.read_bytes()
            assert int.from_bytes(image[24:32],'little')==0x401000
            for j,(a,b) in enumerate(zip(data,image[4096:])):
                if a!=b:
                    raise RuntimeError(f'{path}: first difference at {j:#x}, expected {a:#x} observed {b:#x}')
            assert image[4096:4096+len(data)]==data
        if native or runner:
            r=subprocess.run([path] if native else [*prefix,path],timeout=15,capture_output=True)
            assert (r.returncode,r.stdout,r.stderr)==(status,b'',b''),r
    print(mode,len(cases),'linked executable inspections passed')
if args.native_link:
    print('36 partial links matched direct links byte for byte')
    print('All 36 linked payloads matched reference layout byte for byte')
if not native and not runner:
    print('BLOCKED Linux execution: no native runner or qemu-x86_64')
else:
    print('Executed',2*len(cases),'ELF programs via','native Linux' if native else runner)
print(folder)
