"""Inject short and failed writes into real IronC-built ELF file operations."""
from pathlib import Path
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"scripts"))
try:
    from elf_runner import emulate
except ModuleNotFoundError as error:
    if error.name == "unicorn":
        sys.exit(77)
    raise
from virtual_files import VirtualFiles
build=Path(sys.argv[1]).resolve()
candidate=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/"ironc"

class Sink(VirtualFiles):
    def __init__(self,mode):
        super().__init__({})
        self.mode=mode
        self.writes=0

    def syscall(self,cpu,n,a,b,c):
        if n==1 and a>=3:
            self.writes+=1
            if self.mode=="close" or (self.mode=="retry" and self.writes==2):
                return -5
            if self.mode=="retry":
                c=min(c,3)
            if self.mode=="short":
                c=min(c,37)
        return super().syscall(cpu,n,a,b,c)

class Trace(VirtualFiles):
    def __init__(self):
        super().__init__({})
        self.chunks = {}
        self.read_sizes = []

    def syscall(self,cpu,n,a,b,c):
        if n == 1:
            name = self.fd[a][0] if a >= 3 else a
            self.chunks.setdefault(name, []).append(bytes(cpu.mem_read(b,c)))
        if n == 0:
            self.read_sizes.append(c)
        return super().syscall(cpu,n,a,b,c)

with tempfile.TemporaryDirectory(dir=build) as tmp:
    for level in ("-O0","-O1"):
        exe=Path(tmp)/level
        def compile_one(source):
            cmd=[candidate,"--linux-static","--ld="+str(build/"iron-ld"),"-fintegrated-as",
                 "--verify-each",level,source,build/"libiron.a","-o",exe]
            r=subprocess.run(cmd,capture_output=True,timeout=30)
            assert not r.returncode and not r.stdout and not r.stderr,(cmd,r.stderr[:800])
        compile_one(root/"tests/streams.c")
        for mode in ("normal","short","retry","close"):
            fs=Sink(mode)
            args=["streams"] + ([mode] if mode in ("retry","close") else [])
            status=emulate(exe,args,fs=fs)
            assert (status,fs.stdout,fs.stderr)==(0,b"",b""),(mode,status,fs.stderr)
            if mode in ("normal","short"):
                assert fs.files["/work/a"]==b"abc-07-X12"
                assert fs.files["/work/b"]==b"file"+bytes(i%256 for i in range(10000))
                assert fs.files["/work/last"]==b"before-after"
                if mode=="normal":
                    assert fs.writes<12,fs.writes
            else:
                assert not fs.fd
                assert fs.files["/work/a"]==(b"" if mode=="close" else b"ABCDEFGH")
            print(level,mode,fs.writes,"write calls, output verified")

        compile_one(root/"tests/line_stream.c")
        fs=Trace()
        status=emulate(exe,["lines"],fs=fs)
        assert (status,fs.stdout,fs.stderr)==(0,b"one!2\ntail",b"err\nmore"),(level,status,fs.chunks)
        assert fs.chunks=={
            1:[b"one!2\n", b"tail"], 2:[b"err\n",b"more"],
            "/work/log":[b"a\n",b"b\n",b"1234567",b"8\xffx\n",b"pending",b"!"],
            "/work/buffer":[b"AB",b"C",b"D"]
        },fs.chunks
        assert not fs.fd and fs.read_sizes==[1,1]+[3]*9,(fs.fd,fs.read_sizes)
        print(level,"redirected standard streams, line buffering and input buffer sizes passed")

        compile_one(root/"tests/update_stream.c")
        fs=Sink("normal")
        status=emulate(exe,["update"],fs=fs)
        assert (status,fs.stdout,fs.stderr)==(0,b"",b""),(level,status,fs.stderr)
        assert not fs.fd and fs.files=={"/work/record":b"abZdef"},(fs.fd.keys(),fs.files.keys())
        print(level,"update, exclusive creation, append and temporary files passed")

        # Returning from main must flush files even if no other code refers
        # to exit or atexit. A weak startup reference must not pull in libc.
        plain=Path(tmp)/"flush.c"
        plain.write_text("""#include <stdio.h>
int main(void) {
    FILE *f=fopen("log","w");
    if (!f || setvbuf(f, NULL, _IOFBF, 64) || fputs("buffered",f)<0) return 1;
    return 113;
}
""")
        for source in (plain,root/"tests/termination.c"):
            compile_one(source)
            if source==plain:
                cases=[([],113,b"",b"buffered")]
            else:
                cases=[(args,rc,b"first\nmiddle\nlast\n",b"start-first-middle-last")
                       for args,rc in (([],42),(["exit"],43))]
                cases.extend([(["quick"],44,b"two\none\n",b""),(["immediate"],45,b"",b""),
                              (["full"],46,b"x"*32,b"start-")])
            for args,rc,output,expected in cases:
                fs=Sink("normal")
                status=emulate(exe,["normal",*args],fs=fs)
                assert (status,fs.stdout,fs.stderr)==(rc,output,b""),(args,status,fs.stdout,fs.stderr)
                assert fs.files["/work/log"]==expected and fs.writes==int(bool(expected)),(args,fs.files,fs.writes)
        print(level,"normal, quick and immediate termination, capacity and flush-only checks passed")
