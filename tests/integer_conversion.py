"""Exercise end pointers and saturation for all integer bases in the Linux runtime."""
from pathlib import Path
import json
import platform
import random
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
cc = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix=[]
elif shutil.which('qemu-x86_64'):
    prefix=['qemu-x86_64']
elif (root/'build/emulator/unicorn').is_dir():
    prefix=[sys.executable,root/'scripts/elf_runner.py','--large']
else:
    sys.exit(77)

mask = (1<<64)-1
alphabet = '0123456789abcdefghijklmnopqrstuvwxyz'
rng = random.Random(7283)
cases = []
def digits(n,base):
    result=''
    while n:
        n,d = divmod(n,base)
        result = alphabet[d]+result
    return result or '0'

def add(s,base,stop,number):
    row=[]
    for signed in (True, False):
        limit = (1<<63) - (number>=0) if signed else mask
        overflow = abs(number)>limit
        if overflow:
            value = -limit if signed and number<0 else limit
        else:
            value = number
        row.extend((value&mask,stop,int(overflow)))
    cases.append((s,base,tuple(row)))

for base in range(2,37):
    for value in [0,1,-1,42,-42,2**63-1,2**63,-2**63,-2**63-1,mask,mask+1,-mask,-mask-1,
                  rng.randrange(1<<64),rng.randrange(1<<96)]:
        spelling=digits(abs(value),base)
        if rng.randrange(2):
            spelling=spelling.upper()
        s=' \t'+('-' if value<0 else '+')+spelling
        add(s+'!',base,len(s),value)
for s,stop,n in [('0',1,0),('09',1,0),('0X',1,0),('  +',0,0),('-0xG',2,0),
                 ('-0123!',5,-83),('0x1fG',4,31),('',0,0),('  42x',4,42)]:
    add(s,0,stop,n)
unit='''#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <wchar.h>
#include <unistd.h>
static struct {int base; const char *s;} tests[] = {
'''+''.join('{'+str(b)+','+json.dumps(s)+'},\n' for s,b,_ in cases)+'''};
int main(void) {
    for(unsigned i=0;i<sizeof tests/sizeof tests[0];i++) {
        const char *s = tests[i].s;
        int b = tests[i].base;
        wchar_t wide[128], *w;
        for(int k=0;;k++){wide[k]=s[k]; if(!s[k])break;}
        unsigned long result[6];
        char *e;
        errno=0;
        result[0]=strtoimax(s,&e,b);
        result[1]=e-s;
        result[2]=errno==ERANGE;
        errno=0;
        result[3]=strtoull(s,&e,b);
        result[4]=e-s;
        result[5]=errno==ERANGE;
        errno=0;
        if((unsigned long)wcstoll(wide,&w,b)!=result[0] || w-wide!=result[1] ||
           (errno==ERANGE)!=result[2])return 1;
        errno=0;
        if(wcstoumax(wide,&w,b)!=result[3] || w-wide!=result[4] ||
           (errno==ERANGE)!=result[5])return 2;
        if(write(1,result,sizeof result)!=sizeof result)return 3;
    }
    return 0;
}
'''
with tempfile.TemporaryDirectory(dir=build) as folder:
    work = Path(folder)
    (work/'unit.c').write_text(unit)
    for level in ('-O0','-O1'):
        for path in [root/'tests/integer_text.c',work/'unit.c']:
            exe=work/path.stem
            cmd=[cc,'--linux-static','--ld='+str(build/'iron-ld'),level,'--verify-each',
                 '-fintegrated-as',path,root/'runtime/convert.c',build/'libiron.a','-o',exe]
            r=subprocess.run(cmd,capture_output=True,timeout=40)
            assert (r.returncode,r.stdout,r.stderr)==(0,b'',b''),r
            r=subprocess.run([*prefix,exe],capture_output=True,timeout=45)
            assert not r.returncode and not r.stderr,(path,r.returncode,r.stderr[:500])
            if path.stem=='unit':
                actual=list(struct.iter_unpack('<6Q',r.stdout))
                assert len(actual)==len(cases),len(actual)
                for (s,b,expected),got in zip(cases,actual):
                    assert got==expected,(s,b,expected,got)
            else:
                assert not r.stdout
        print(level,len(cases),'inputs,',len(cases)*4,'narrow and wide conversions passed')
