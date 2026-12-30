"""Cross-check narrow formatted input, including arbitrary short reads."""
from pathlib import Path
import random
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'scripts'))
try:
    from elf_runner import emulate
except ModuleNotFoundError as error:
    if error.name == 'unicorn':
        sys.exit(77)
    raise
from virtual_files import VirtualFiles

build = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
cc = Path(sys.argv[3]).resolve() if len(sys.argv)>3 else build/'ironc'
source = r'''#include <stdio.h>
#include <stdarg.h>
#include <string.h>
static int read_fields(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int rc = vscanf(fmt, ap);
    va_end(ap);
    return rc;
}
int main(void) {
    for (int i=0; i<256; i++) {
        int value, length=-1;
        unsigned hex, octal;
        long long wide;
        float f;
        double x;
        char word[9];
        if (scanf("%i:%x/%o ", &value, &hex, &octal)!=3) return 1;
        if (read_fields("%lld %f %la %8[a-z0-9]%n", &wide, &f, &x, word, &length)!=4) return 2;
        if (getchar()!='!' || getchar()!='\n') return 3;
        unsigned bits;
        unsigned long large;
        memcpy(&bits, &f, sizeof bits);
        memcpy(&large, &x, sizeof large);
        printf("%d %u %u %lld %x %lx %s %d\n", value, hex, octal, wide, bits, large, word, length);
    }
    int n;
    return scanf("%d", &n)!=EOF;
}
'''
rng = random.Random(11987)
lines = []
for i in range(256):
    v = rng.randrange(-100000,100000)
    auto = str(v) if i%3==0 else ('-' if v<0 else '')+('0'+format(abs(v),'o') if i%3==1 else hex(abs(v)))
    f = rng.randrange(-100000,100000)/1024
    x = rng.randrange(-100000,100000)/32768
    lines.append(f'{auto}:{rng.getrandbits(32):X}/{rng.getrandbits(32):o}\t'
                 f'{rng.randrange(-2**62,2**62)} {f:.9e} {x.hex()} word{i}!\n')
payload = ''.join(lines).encode()

class Feed(VirtualFiles):
    def __init__(self, limit):
        super().__init__({})
        self.limit = limit
        self.pos = 0

    def syscall(self, cpu, number, a, b, c):
        if number==0 and a==0:
            data = payload[self.pos:self.pos+min(c,self.limit)]
            if data:
                cpu.mem_write(b,data)
            self.pos += len(data)
            return len(data)
        return super().syscall(cpu,number,a,b,c)

with tempfile.TemporaryDirectory(dir=build) as tmp:
    work = Path(tmp)
    (work/'feed.c').write_text(source)
    def run(*cmd,data=b''):
        p = subprocess.run(cmd,cwd=work,input=data,capture_output=True,timeout=40)
        assert p.returncode==0 and not p.stderr,(cmd,p.returncode,p.stderr[:500])
        return p.stdout
    for file in (root/'tests/scan.c',work/'feed.c'):
        assert not run(ref,'-std=c17','-pedantic-errors',file,'-o','reference')
        expected = run(work/'reference',data=payload)
        if file.stem=='feed':
            assert len(expected.splitlines())==256
        for mode in ('-O0','-O1'):
            exe = work/'test'
            assert not run(cc,mode,'--verify-each','-fintegrated-as','--linux-static',
                           '--ld='+str(build/'iron-ld'),file,root/'runtime/scan.c',build/'libiron.a','-o',exe)
            for limit in ((1,37,4096) if file.stem=='feed' else (4096,)):
                fs = Feed(limit)
                stats = {}
                rc = emulate(exe,['scan'],fs=fs,budget=300_000_000,stats=stats)
                if (rc,fs.stdout,fs.stderr)!=(0,expected,b''):
                    off = next((i for i,(a,b) in enumerate(zip(fs.stdout,expected)) if a!=b),0)
                    raise RuntimeError((file,mode,limit,rc,off,fs.stdout[off:off+100],expected[off:off+100],fs.stderr))
                assert not fs.files and not fs.fd and not fs.dirs and not stats['remaining']
                print(mode,file.stem,limit,'byte read limit matched',len(expected),'output bytes')
