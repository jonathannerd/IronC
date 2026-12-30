"""Check ELF TLS syntax, symbol type and relocation constraints."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
target = "--target=x86_64-linux-gnu"
root = Path(__file__).resolve().parents[1]
errors = [
    "_Thread_local int f(void);",
    "_Thread_local typedef int bad;",
    "_Thread_local static extern int bad;",
    "_Thread_local _Thread_local int bad;",
    "void f(void){_Thread_local int bad;}",
    "int f(_Thread_local int bad);",
    "int bad; extern _Thread_local int bad;",
    "extern _Thread_local int bad; int bad;",
    "_Thread_local int bad; int *p=&bad;",
    "void f(void){static _Thread_local int bad; static int *p=&bad;}",
    "int bad; void f(void){extern _Thread_local int bad;}",
    "void f(int n){static _Thread_local int a[n];}",
]

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    obj = path / "unit.o"
    obj.write_bytes(b"keep")
    bad = path / "bad.c"
    for code in errors:
        bad.write_text(code)
        r = subprocess.run([cc, target, "-fintegrated-as", "-c", bad, "-o", obj],
                           timeout=10, capture_output=True)
        assert r.returncode == 1 and b'bad.c:1:' in r.stderr and not r.stdout, (code,r)
        assert obj.read_bytes() == b"keep"
    print(len(errors), "TLS diagnostics preserved the destination")
    for src in ("tls_main.c", "tls_data.c"):
        for opt in ("-O0", "-O1"):
            r = subprocess.run([cc,target,opt,"--verify-each","-fintegrated-as","-c",
                                root/"tests"/src,"-o",obj],timeout=15,capture_output=True)
            assert not r.returncode and not r.stdout and not r.stderr,r
            data = obj.read_bytes()
            off = struct.unpack_from("<Q",data,40)[0]
            count, strings = struct.unpack_from("<HH",data,60)
            sections = [struct.unpack_from("<IIQQQQIIQQ",data,off+64*i) for i in range(count)]
            def string(idx,n):
                start = sections[idx][4]+n
                return data[start:data.index(b'\0',start)].decode()
            names = {string(strings,s[0]):i for i,s in enumerate(sections)}
            tls = names[".tdata"]
            assert sections[tls][1:3]==(1,0x403)
            tbss = names.get(".tbss")
            if src=="tls_data.c":
                assert tbss and sections[tbss][1:3]==(8,0x403)
                assert sections[tbss][5]>=5007 and sections[tbss][8]==16
                assert sections[tls][5]<64 and len(data)<4096
            sym = sections[names[".symtab"]]
            entries = [struct.unpack_from("<IBBHQQ",data,i)
                       for i in range(sym[4],sym[4]+sym[5],24)]
            rel = sections[names[".rela.text"]]
            targets = set()
            for i in range(rel[4],rel[4]+rel[5],24):
                _,kind,idx,addend = struct.unpack_from("<QIIq",data,i)
                if kind == 23:
                    n,info,_,section,_,_ = entries[idx]
                    assert info&15==6 and section in (0,tls,tbss) and addend==0
                    targets.add(string(sym[6],n))
            assert "counter" in targets and "private_value" in targets
            if src=="tls_data.c":
                assert sections[tls][8]>=8
                locations={string(sym[6],n):section for n,info,_,section,_,_ in entries
                           if info&15==6}
                assert locations["large"]==tbss
                assert locations["counter"]==locations["shared_address"]==tls
                assert sections[names[".rela.tdata"]][5]==24
            print(src,opt,"TLS template, symbols and TPOFF32 relocations passed")
