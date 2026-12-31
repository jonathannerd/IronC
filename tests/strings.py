"""Compare complete string-operation results with the external platform library."""
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
cc = Path(sys.argv[3]).resolve() if len(sys.argv)>3 else build/'ironc'
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix=[]
elif shutil.which('qemu-x86_64'):
    prefix=['qemu-x86_64']
elif (root/'build/emulator/unicorn').is_dir():
    prefix=[sys.executable,root/'scripts/elf_runner.py','--large']
else:
    sys.exit(77)

def run(*cmd,output=False):
    p=subprocess.run(cmd,cwd=work,timeout=60,capture_output=True)
    assert p.returncode==0 and not p.stderr,(cmd,p.returncode,p.stderr[:800])
    assert output or not p.stdout,(cmd,p.stdout[:120])
    return p.stdout

def compare(actual,columns=272):
    assert len(actual)==len(expected),(len(actual),len(expected))
    if actual!=expected:
        i=next(i for i,(a,b) in enumerate(zip(actual,expected)) if a!=b)//4
        values=[struct.unpack_from('<i',buf,4*i)[0] for buf in (actual,expected)]
        raise AssertionError(('row and column', divmod(i,columns), 'actual and reference',values))

with tempfile.TemporaryDirectory(dir=build) as folder:
    work = Path(folder)
    for name,size in (('string_ops',0), ('string_compare',512*272*4), ('wide_class',129*12),
                      ('multibyte',0), ('wide_format',4), ('wide_output',16+256*96*4),
                      ('wide_input',256*4*8)):
        source=root/'tests'/(name+'.c')
        reporting = ['-DREPORT'] if name in ('wide_class','wide_format','wide_output','wide_input') else []
        run(ref,'-std=c17','-fno-builtin',*reporting,source,'-o','reference')
        expected=run(work/'reference',output=True)
        assert len(expected)==size
        if name=='wide_input':
            for i,row in enumerate(struct.iter_unpack('<4q',expected)):
                value=i*123456789-20000000000
                number=0xffffffff-i
                count=len(f'{value}|{number:08x}|{(i-128)/8:.3f}')
                assert row==(value,number,i-128,count),(i,row)
        if name=='wide_class':
            for i,row in enumerate(struct.iter_unpack('<III',expected)):
                if i==128:
                    assert row==(0,0xffffffff,0xffffffff)
                    continue
                c=chr(i)
                graph=33<=i<=126
                classes=(c.isalnum(),c.isalpha(),c in ' \t',i<32 or i==127,
                         c.isdigit(),graph,c.islower(),32<=i<=126,graph and not c.isalnum(),
                         c in ' \t\n\r\f\v',c.isupper(),c in '0123456789abcdefABCDEF')
                mask=sum(1<<k for k,v in enumerate(classes) if v)
                assert row==(mask,ord(c.upper()),ord(c.lower())),(i,row)
        for opt in ('-O0','-O1'):
            flags=[cc,'--verify-each','-fintegrated-as',opt,*reporting,source]
            host=[root/'runtime/string.c'] if name.startswith('string_') else []
            target={'wide_class':['-DTARGET_ASCII'], 'multibyte':['-DTEST_UCHAR'],
                    'wide_format':['-DTEST_ASCII'], 'wide_output':['-DTEST_WIDE_OUTPUT'],
                    'wide_input':['-DTEST_WIDE_INPUT']}.get(name,[])
            run(*flags,*host,'-o','host')
            compare(run(work/'host',output=True),96 if name=='wide_output' else 272)
            run(*flags,*target,'--linux-static','--ld='+str(build/'iron-ld'),build/'libiron.a','-o','linux')
            elf=run(*prefix,work/'linux',output=True)
            if name=='wide_output':
                assert elf[:16]==struct.pack('<4i',91,0,93,0),elf[:16]
                assert elf[16:]==expected[16:], 'wide formatted rows differ'
                print(opt,'256 wide output rows matched, embedded zero hosted and ELF',
                      struct.unpack('<4i',expected[:16]),struct.unpack('<4i',elf[:16]))
                continue
            if name=='wide_format':
                # Darwin reports 16 after the wide scanset in this example.
                # Both readers leave 'c' next, after 13 actual input bytes.
                assert elf==struct.pack('<i',13),elf
                print(opt,'wide formatting passed, hosted reference and ELF counts',
                      struct.unpack('<i',expected)[0],13)
                continue
            compare(elf)
            print(opt,name,len(expected),'bytes matched hosted and ELF with platform reference')
