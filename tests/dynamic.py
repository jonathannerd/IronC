"""Compare varying stack shapes, dynamic strides and scope exits with a C17 partner."""
from pathlib import Path
import random
import re
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
count = int(sys.argv[3]) if len(sys.argv)>3 else 24

def generate(seed):
    rng = random.Random(seed)
    rows, cols = rng.randrange(2,13), rng.randrange(2,17)
    coeff = rng.randrange(5,500)
    salt = rng.randrange(1,10000)
    suffix = rng.choice(["cols", "(cols+2)", "cols*2"])
    declaration = rng.choice(["unsigned a[rows][cols]", "typedef unsigned Row[cols]; Row a[rows]"])
    style = rng.choice(["static restrict rows", "", "rows"])
    return f"""
static unsigned work{seed}(int rows, int cols, unsigned a[{style}][cols], unsigned v) {{
    int width=cols;
    cols++;
    unsigned (*p)[width]=a;
    void *base=a;
    unsigned seen=0;
    v += sizeof *p;
    for(int i=0;i<rows;i++){{
        unsigned buf[width + (i%3)];
        for(int j=0;j<width;j++)
            buf[j]=p[i][j]+{coeff}u*(unsigned)i+(unsigned)j;
        seen+=((unsigned (*)[width])base)[i][v%width];
        v^=seen+(unsigned)sizeof *(unsigned (*)[width])base;
        v += buf[i%width];
        if ((v%5u)==0) continue;
        if ((v%11u)==0) break;
        {{
            unsigned copy[rows+cols];
            copy[i]=v^buf[width-1];
            v=copy[i]*33u+(unsigned)sizeof copy;
            if ((v&31u)==13u) goto done;
        }}
    }}
done:
    return v;
}}
static unsigned run{seed}(int t) {{
    int rows={rows}+t%3,cols={cols}+t%5;
    int w={suffix};
    cols=w;
    unsigned state={salt}u + (unsigned)t;
    {declaration};
    for(int i=0;i<rows;i++) for(int j=0;j<cols;j++) {{
        state=state*1664525u+1013904223u;
        a[i][j]=state;
    }}
    unsigned result=work{seed}(rows,cols,a,state);
    return result+(unsigned)sizeof a;
}}
"""

def run(*cmd):
    r = subprocess.run(cmd, cwd=work, capture_output=True, timeout=90)
    if r.returncode or r.stderr:
        raise RuntimeError((cmd,r.returncode,r.stderr[:800]))
    return r.stdout

seeds = range(72100,72100+count)
source = "#include <stdio.h>\n"+''.join(generate(i) for i in seeds)
source += "int main(void){ for(int t=0;t<16;t++){\n"
source += ''.join(f'printf("%u\\n",run{i}(t));\n' for i in seeds)
source += "}return 0;}\n"
with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    (work/"matrix.c").write_text(source)
    try:
        static = Path(__file__).resolve().with_name('static_vm.c')
        for level in ("-O0","-O1"):
            run(ref,"-std=c17","-pedantic-errors",level,static,"-o","partner")
            assert run("./partner")==b''
            run(cc,level,"--verify-each","-fintegrated-as",static,"-o","actual")
            assert run("./actual")==b''
        print("block static pointers with runtime bounds passed at both levels")
        fixture=static.with_name("vm_expression.c")
        for level in ("-O0","-O1"):
            run(ref,"-std=c17","-pedantic-errors",level,fixture,"-o","ref-vm")
            assert run("./ref-vm")==b""
            for mode in ("c99","c11","c17"):
                run(cc,level,"-std="+mode,"--verify-each","-fintegrated-as",fixture,"-o","vm")
                assert run("./vm")==b""
        print("six expression-bound runs with 168 counted evaluations each passed")
        invalid=[
            "int n;void *p=(int (*)[n])0;",
            "int f(int n){return ((int [n]){1})[0];}",
            "int f(int n,void *p){return ((int (*)[n][0])p)[0][0][0];}",
            "int f(int n,void *p){return ((int (*)[1.25])p)[0][0];}",
            "int f(int n,void *p){return ((int (*)[*])p)[0][0];}",
            "int f(int n){return _Generic(0,int (*)[n]:1,default:0);}",
            "int f(int n){struct S{int (*p)[n];};return 0;}",
            "int f(int n,void *p){return ((int (*)[static n])p)[0][0];}",
        ]
        out=work/'kept.o'
        for text in invalid:
            (work/'reject.c').write_text(text+'\n')
            out.write_bytes(b'original')
            r=subprocess.run([cc,'-O1','--verify-each','-fintegrated-as','-c','reject.c','-o',out],
                             cwd=work,capture_output=True,timeout=15)
            assert r.returncode==1 and not r.stdout and re.search(rb'reject.c:\d+:\d+: error:',r.stderr),(text,r)
            assert out.read_bytes()==b'original' and not list(work.glob('.ironc.*'))
        print(len(invalid),"invalid variably modified types rejected with output preserved")
        run(ref,"-std=c17","-O0","matrix.c","-o","reference")
        expected=run("./reference").splitlines()
        assert len(expected)==count*16
        for level in ("-O0","-O1"):
            run(cc,"--verify-each","-fintegrated-as",level,"matrix.c","-o",level[1:])
            observed=run("./"+level[1:]).splitlines()
            assert len(observed)==len(expected)
            for k,(got,want) in enumerate(zip(observed,expected)):
                assert got==want,(level,seeds[k%count],k//count,got,want)
            print(level,count,"generated function pairs,",len(observed),"results matched")
    except Exception as e:
        dump=Path(tempfile.mkdtemp(prefix="dynamic-failure-",dir=cc.parent))
        (dump/"matrix.c").write_text(source)
        (dump/"failure.txt").write_text(repr(e))
        raise RuntimeError(dump) from e
