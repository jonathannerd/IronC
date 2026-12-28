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

with tempfile.TemporaryDirectory(dir=build) as tmp:
    for level in ("-O0","-O1"):
        exe=Path(tmp)/level
        cmd=[candidate,"--linux-static","--ld="+str(build/"iron-ld"),"-fintegrated-as",
             "--verify-each",level,root/"tests/streams.c",build/"libiron.a","-o",exe]
        r=subprocess.run(cmd,capture_output=True,timeout=30)
        assert not r.returncode and not r.stdout and not r.stderr,(cmd,r.stderr[:800])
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
